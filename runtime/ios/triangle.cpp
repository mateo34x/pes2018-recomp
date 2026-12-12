// SPDX-License-Identifier: GPL-3.0-only
#include "triangle.h"
#include "xenos_probe.h"
#include "../gpu/vulkan/bindings.h"
#include "../kernel/durable.h"

#define VK_USE_PLATFORM_METAL_EXT
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_beta.h>
#include "../gpu/vulkan/descriptor_limits.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <span>
#include <stdexcept>
#include <vector>

namespace
{
    void Check(VkResult result, const char* operation)
    {
        if (result != VK_SUCCESS)
            throw std::runtime_error(std::string(operation) + " (VkResult " + std::to_string(result) + ")");
    }

    template<typename Item, typename Enumerate>
    std::vector<Item> EnumerateAll(Enumerate enumerate)
    {
        for (;;)
        {
            uint32_t count = 0;
            Check(enumerate(&count, static_cast<Item*>(nullptr)), "Vulkan enumeration count");
            if (!count) return {};
            std::vector<Item> items(count);
            const auto result = enumerate(&count, items.data());
            if (result == VK_INCOMPLETE) continue;
            Check(result, "Vulkan enumeration");
            items.resize(count);
            return items;
        }
    }

    bool HasExtension(const std::vector<VkExtensionProperties>& extensions, const char* name)
    {
        return std::any_of(extensions.begin(), extensions.end(), [name](const auto& extension) {
            return std::strcmp(extension.extensionName, name) == 0;
        });
    }

    std::vector<uint32_t> ShaderWords(const std::filesystem::path& file)
    {
        std::ifstream input(file, std::ios::binary | std::ios::ate);
        const auto size = static_cast<std::streamoff>(input.tellg());
        if (size < 20 || size > 1024 * 1024 || size % 4)
            throw std::runtime_error("Recurso SPIR-V inválido");
        std::vector<uint32_t> words(static_cast<size_t>(size) / sizeof(uint32_t));
        if (!input.seekg(0) || !input.read(reinterpret_cast<char*>(words.data()), size) || words[0] != 0x07230203)
            throw std::runtime_error("No se pudo leer el recurso SPIR-V");
        return words;
    }

    constexpr size_t MaxCacheBytes = 4 * 1024 * 1024;

    bool CompatibleCache(const std::vector<char>& data, const VkPhysicalDeviceProperties& device)
    {
        VkPipelineCacheHeaderVersionOne header{};
        if (data.size() < sizeof(header)) return false;
        std::memcpy(&header, data.data(), sizeof(header));
        return header.headerSize == sizeof(header) &&
               header.headerVersion == VK_PIPELINE_CACHE_HEADER_VERSION_ONE &&
               header.vendorID == device.vendorID && header.deviceID == device.deviceID &&
               std::memcmp(header.pipelineCacheUUID, device.pipelineCacheUUID, VK_UUID_SIZE) == 0;
    }
}

struct ios_host::Triangle::State
{
    struct Image
    {
        VkImageView view{};
        VkFramebuffer framebuffer{};
        VkSemaphore presented{};
    };

    std::filesystem::path resources;
    std::filesystem::path cacheFile;
    VkInstance instance{};
    VkSurfaceKHR surface{};
    VkPhysicalDevice physical{};
    VkPhysicalDeviceProperties properties{};
    std::string capabilities;
    VkDevice device{};
    VkQueue queue{};
    uint32_t family{};
    VkCommandPool pool{};
    VkCommandBuffer commands{};
    VkFence finished{};
    VkSemaphore acquired{};
    VkPipelineCache cache{};
    VkSwapchainKHR swapchain{};
    VkRenderPass renderPass{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
    VkPipeline xenosPipeline{};
    bool useXenos = false;
    std::string xenosError;
    VkExtent2D extent{};
    VkExtent2D requested{};
    bool resize = true;
    std::vector<Image> images;

    ~State()
    {
        if (device)
        {
            vkDeviceWaitIdle(device);
            DestroySwapchain();
            if (cache) vkDestroyPipelineCache(device, cache, nullptr);
            if (finished) vkDestroyFence(device, finished, nullptr);
            if (acquired) vkDestroySemaphore(device, acquired, nullptr);
            if (pool) vkDestroyCommandPool(device, pool, nullptr);
            vkDestroyDevice(device, nullptr);
        }
        if (surface) vkDestroySurfaceKHR(instance, surface, nullptr);
        if (instance) vkDestroyInstance(instance, nullptr);
    }

    void DestroySwapchain()
    {
        for (auto image : images)
        {
            if (image.framebuffer) vkDestroyFramebuffer(device, image.framebuffer, nullptr);
            if (image.view) vkDestroyImageView(device, image.view, nullptr);
            if (image.presented) vkDestroySemaphore(device, image.presented, nullptr);
        }
        images.clear();
        if (xenosPipeline) vkDestroyPipeline(device, xenosPipeline, nullptr);
        if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
        if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
        if (renderPass) vkDestroyRenderPass(device, renderPass, nullptr);
        if (swapchain) vkDestroySwapchainKHR(device, swapchain, nullptr);
        pipeline = {};
        xenosPipeline = {};
        layout = {};
        renderPass = {};
        swapchain = {};
    }

    void CreateInstance(const void* layer)
    {
        auto available = EnumerateAll<VkExtensionProperties>([](auto* count, auto* data) {
            return vkEnumerateInstanceExtensionProperties(nullptr, count, data);
        });
        std::vector extensions{VK_KHR_SURFACE_EXTENSION_NAME, VK_EXT_METAL_SURFACE_EXTENSION_NAME};
        for (const auto* extension : extensions)
            if (!HasExtension(available, extension)) throw std::runtime_error(extension);

        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "PES2018-iOS";
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        info.pApplicationInfo = &app;
        // Portability enumeration is advertised by the Vulkan loader.
        // Statically linked MoltenVK can enumerate directly without it.
        if (HasExtension(available, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME))
        {
            extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
            info.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
        }
        info.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        info.ppEnabledExtensionNames = extensions.data();
        Check(vkCreateInstance(&info, nullptr, &instance), "vkCreateInstance");
        auto createSurface = reinterpret_cast<PFN_vkCreateMetalSurfaceEXT>(
            vkGetInstanceProcAddr(instance, "vkCreateMetalSurfaceEXT"));
        if (!createSurface) throw std::runtime_error("vkCreateMetalSurfaceEXT no está disponible");
        VkMetalSurfaceCreateInfoEXT metal{VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT};
        metal.pLayer = layer;
        Check(createSurface(instance, &metal, nullptr, &surface), "vkCreateMetalSurfaceEXT");
    }

    void CreateDevice()
    {
        const auto devices = EnumerateAll<VkPhysicalDevice>([&](auto* count, auto* data) {
            return vkEnumeratePhysicalDevices(instance, count, data);
        });
        for (auto candidate : devices)
        {
            const auto available = EnumerateAll<VkExtensionProperties>([&](auto* count, auto* data) {
                return vkEnumerateDeviceExtensionProperties(candidate, nullptr, count, data);
            });
            if (!HasExtension(available, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) continue;
            uint32_t count = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(candidate, &count, nullptr);
            std::vector<VkQueueFamilyProperties> families(count);
            vkGetPhysicalDeviceQueueFamilyProperties(candidate, &count, families.data());
            for (uint32_t index = 0; index < count; ++index)
            {
                if (!(families[index].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
                VkBool32 support = VK_FALSE;
                Check(vkGetPhysicalDeviceSurfaceSupportKHR(candidate, index, surface, &support),
                      "vkGetPhysicalDeviceSurfaceSupportKHR");
                if (!support) continue;

                const float priority = 1.0f;
                VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
                queueInfo.queueFamilyIndex = index;
                queueInfo.queueCount = 1;
                queueInfo.pQueuePriorities = &priority;
                std::vector extensions{VK_KHR_SWAPCHAIN_EXTENSION_NAME};
                if (HasExtension(available, VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME))
                    extensions.push_back(VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME);

                VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
                info.queueCreateInfoCount = 1;
                info.pQueueCreateInfos = &queueInfo;
                info.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
                info.ppEnabledExtensionNames = extensions.data();
                Check(vkCreateDevice(candidate, &info, nullptr, &device), "vkCreateDevice");
                physical = candidate;
                family = index;
                vkGetPhysicalDeviceProperties(physical, &properties);
                QueryCapabilities(available);
                vkGetDeviceQueue(device, family, 0, &queue);
                return;
            }
        }
        throw std::runtime_error("MoltenVK no encontró una cola de gráficos y presentación");
    }

    void QueryCapabilities(const std::vector<VkExtensionProperties>& available)
    {
        VkPhysicalDeviceDescriptorIndexingFeatures indexing{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES};
        VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        if (properties.apiVersion >= VK_API_VERSION_1_2 ||
            HasExtension(available, VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME))
            features.pNext = &indexing;
        vkGetPhysicalDeviceFeatures2(physical, &features);

        VkImageFormatProperties depth{};
        const bool hasDepth = vkGetPhysicalDeviceImageFormatProperties(
            physical, VK_FORMAT_D32_SFLOAT, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, 0, &depth) == VK_SUCCESS;
        const auto yes = [](VkBool32 value) { return value ? "sí" : "no"; };
        std::ostringstream summary;
        summary << "BC: " << yes(features.features.textureCompressionBC)
                << " · ASTC: " << yes(features.features.textureCompressionASTC_LDR)
                << " · geometry: " << yes(features.features.geometryShader)
                << " · muestreo no uniforme: " << yes(indexing.shaderSampledImageArrayNonUniformIndexing)
                << " · arrays dinámicos: " << yes(indexing.runtimeDescriptorArray)
                << " · D32: " << yes(hasDepth)
                << " · D32 MSAA 4x: " << yes(hasDepth && (depth.sampleCounts & VK_SAMPLE_COUNT_4_BIT))
                << " · muestreadores por etapa: " << properties.limits.maxPerStageDescriptorSamplers;
        if (const auto limit = vk::bindings::FixedLayoutLimit(properties.limits))
            summary << " · NativeRender fijo requiere " << limit.required << " para " << limit.name;
        capabilities = summary.str();
    }

    void CreateCommands()
    {
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = family;
        Check(vkCreateCommandPool(device, &poolInfo, nullptr, &pool), "vkCreateCommandPool");
        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool = pool;
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount = 1;
        Check(vkAllocateCommandBuffers(device, &allocate, &commands), "vkAllocateCommandBuffers");
        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        Check(vkCreateFence(device, &fence, nullptr, &finished), "vkCreateFence");
        const VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        Check(vkCreateSemaphore(device, &semaphore, nullptr, &acquired), "vkCreateSemaphore");
    }

    void CreateCache(const std::filesystem::path& directory)
    {
        std::ostringstream name;
        name << "triangle-mvk-" << std::hex << properties.vendorID << '-' << properties.deviceID
             << '-' << properties.driverVersion << '-';
        for (auto byte : properties.pipelineCacheUUID) name << std::setw(2) << std::setfill('0') << unsigned(byte);
        cacheFile = directory / (name.str() + ".bin");
        std::vector<char> bytes;
        std::ifstream input(cacheFile, std::ios::binary | std::ios::ate);
        const auto size = static_cast<std::streamoff>(input.tellg());
        if (size > 0 && static_cast<size_t>(size) <= MaxCacheBytes)
        {
            bytes.resize(static_cast<size_t>(size));
            if (!input.seekg(0) || !input.read(bytes.data(), size) || !CompatibleCache(bytes, properties))
                bytes.clear();
        }
        VkPipelineCacheCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        info.initialDataSize = bytes.size();
        info.pInitialData = bytes.empty() ? nullptr : bytes.data();
        auto result = vkCreatePipelineCache(device, &info, nullptr, &cache);
        if (result != VK_SUCCESS && !bytes.empty())
        {
            info.initialDataSize = 0;
            info.pInitialData = nullptr;
            result = vkCreatePipelineCache(device, &info, nullptr, &cache);
        }
        Check(result, "vkCreatePipelineCache");
    }

    void SaveCache()
    {
        size_t size = 0;
        if (vkGetPipelineCacheData(device, cache, &size, nullptr) != VK_SUCCESS || !size || size > MaxCacheBytes)
            return;
        std::vector<char> bytes(size);
        if (vkGetPipelineCacheData(device, cache, &size, bytes.data()) != VK_SUCCESS) return;
        bytes.resize(size);
        if (CompatibleCache(bytes, properties)) kernel::WriteFileAtomically(cacheFile, bytes.data(), bytes.size());
    }

    void CreateRenderPass(VkFormat format)
    {
        VkAttachmentDescription color{};
        color.format = format;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        const VkAttachmentReference attachment{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &attachment;
        VkSubpassDependency dependency{};
        dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
        dependency.dstSubpass = 0;
        dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        pass.attachmentCount = 1;
        pass.pAttachments = &color;
        pass.subpassCount = 1;
        pass.pSubpasses = &subpass;
        pass.dependencyCount = 1;
        pass.pDependencies = &dependency;
        Check(vkCreateRenderPass(device, &pass, nullptr, &renderPass), "vkCreateRenderPass");
    }

    void BuildPipeline(std::span<const uint32_t> vertexWords, std::span<const uint32_t> fragmentWords,
                       VkPipeline& output)
    {
        struct ShaderModules
        {
            VkDevice device;
            std::array<VkShaderModule, 2> modules{};
            ~ShaderModules()
            {
                for (auto module : modules) if (module) vkDestroyShaderModule(device, module, nullptr);
            }
        } shaders{device};

        const std::array code{vertexWords, fragmentWords};
        const std::array stages{VK_SHADER_STAGE_VERTEX_BIT, VK_SHADER_STAGE_FRAGMENT_BIT};
        std::array<VkPipelineShaderStageCreateInfo, 2> stageInfo{};
        for (size_t i = 0; i < code.size(); ++i)
        {
            const auto words = code[i];
            VkShaderModuleCreateInfo module{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            module.codeSize = words.size() * sizeof(uint32_t);
            module.pCode = words.data();
            Check(vkCreateShaderModule(device, &module, nullptr, &shaders.modules[i]), "vkCreateShaderModule");
            stageInfo[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stageInfo[i].stage = stages[i];
            stageInfo[i].module = shaders.modules[i];
            stageInfo[i].pName = "main";
        }

        const VkPipelineVertexInputStateCreateInfo vertex{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        const VkViewport viewport{0, 0, float(extent.width), float(extent.height), 0, 1};
        const VkRect2D scissor{{0, 0}, extent};
        VkPipelineViewportStateCreateInfo view{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        view.viewportCount = 1;
        view.pViewports = &viewport;
        view.scissorCount = 1;
        view.pScissors = &scissor;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        raster.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo sample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        sample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState color{};
        color.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                               VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blend.attachmentCount = 1;
        blend.pAttachments = &color;
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.stageCount = stageInfo.size();
        info.pStages = stageInfo.data();
        info.pVertexInputState = &vertex;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &view;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &sample;
        info.pColorBlendState = &blend;
        info.layout = layout;
        info.renderPass = renderPass;
        Check(vkCreateGraphicsPipelines(device, cache, 1, &info, nullptr, &output), "vkCreateGraphicsPipelines");
    }

    void CreatePipeline()
    {
        const VkPushConstantRange pixel{
            VK_SHADER_STAGE_FRAGMENT_BIT, vk::bindings::kPixelPushOffset, vk::bindings::kPixelPushBytes};
        VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &pixel;
        Check(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &layout), "vkCreatePipelineLayout");
        const auto vertex = ShaderWords(resources / "triangle.vert.spv");
        BuildPipeline(vertex, ShaderWords(resources / "triangle.frag.spv"), pipeline);
        xenosError.clear();
        try
        {
            const auto guestShader = TranslateColorProbe();
            if (!guestShader.ok) throw std::runtime_error(guestShader.error);
            BuildPipeline(vertex, guestShader.spirv, xenosPipeline);
        }
        catch (const std::exception& error)
        {
            if (xenosPipeline) vkDestroyPipeline(device, xenosPipeline, nullptr);
            xenosPipeline = {};
            useXenos = false;
            xenosError = error.what();
        }
        SaveCache();
    }

    bool Rebuild(uint32_t width, uint32_t height)
    {
        VkSurfaceCapabilitiesKHR caps{};
        Check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps),
              "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
        extent = caps.currentExtent;
        if (extent.width == std::numeric_limits<uint32_t>::max())
        {
            extent.width = std::clamp(width, caps.minImageExtent.width, caps.maxImageExtent.width);
            extent.height = std::clamp(height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }
        if (!extent.width || !extent.height) return false;

        const auto formats = EnumerateAll<VkSurfaceFormatKHR>([&](auto* count, auto* data) {
            return vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, count, data);
        });
        if (formats.empty() || !(caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT))
            throw std::runtime_error("Superficie Metal sin formato de color utilizable");
        auto format = formats.front();
        for (auto option : formats)
        {
            if (option.format == VK_FORMAT_B8G8R8A8_UNORM && option.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
            {
                format = option;
                break;
            }
        }
        if (format.format == VK_FORMAT_UNDEFINED) format.format = VK_FORMAT_B8G8R8A8_UNORM;

        VkCompositeAlphaFlagBitsKHR alpha{};
        for (auto option : {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                            VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR})
        {
            if (caps.supportedCompositeAlpha & option) { alpha = option; break; }
        }
        if (!alpha) throw std::runtime_error("Superficie Metal sin modo de composición compatible");

        Check(vkDeviceWaitIdle(device), "vkDeviceWaitIdle");
        DestroySwapchain();
        uint32_t count = std::max(caps.minImageCount, 3u);
        if (caps.maxImageCount) count = std::min(count, caps.maxImageCount);
        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface = surface;
        info.minImageCount = count;
        info.imageFormat = format.format;
        info.imageColorSpace = format.colorSpace;
        info.imageExtent = extent;
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.preTransform = caps.currentTransform;
        info.compositeAlpha = alpha;
        info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        info.clipped = VK_TRUE;
        const auto result = vkCreateSwapchainKHR(device, &info, nullptr, &swapchain);
        if (result == VK_ERROR_OUT_OF_DATE_KHR) return false;
        Check(result, "vkCreateSwapchainKHR");

        CreateRenderPass(format.format);
        CreatePipeline();
        const auto buffers = EnumerateAll<VkImage>([&](auto* length, auto* data) {
            return vkGetSwapchainImagesKHR(device, swapchain, length, data);
        });
        images.resize(buffers.size());
        for (size_t i = 0; i < buffers.size(); ++i)
        {
            auto& image = images[i];
            VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            view.image = buffers[i];
            view.viewType = VK_IMAGE_VIEW_TYPE_2D;
            view.format = format.format;
            view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            Check(vkCreateImageView(device, &view, nullptr, &image.view), "vkCreateImageView");
            VkFramebufferCreateInfo frame{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            frame.renderPass = renderPass;
            frame.attachmentCount = 1;
            frame.pAttachments = &image.view;
            frame.width = extent.width;
            frame.height = extent.height;
            frame.layers = 1;
            Check(vkCreateFramebuffer(device, &frame, nullptr, &image.framebuffer), "vkCreateFramebuffer");
            const VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            Check(vkCreateSemaphore(device, &semaphore, nullptr, &image.presented), "vkCreateSemaphore");
        }
        requested = {width, height};
        resize = false;
        return true;
    }

    bool Draw(uint32_t width, uint32_t height)
    {
        if (!width || !height) return false;
        if ((resize || width != requested.width || height != requested.height) && !Rebuild(width, height))
            return false;
        auto result = vkGetFenceStatus(device, finished);
        if (result == VK_NOT_READY) return false;
        Check(result, "vkGetFenceStatus");
        uint32_t index = 0;
        result = vkAcquireNextImageKHR(device, swapchain, 0, acquired, VK_NULL_HANDLE, &index);
        if (result == VK_ERROR_OUT_OF_DATE_KHR) { resize = true; return false; }
        if (result == VK_NOT_READY || result == VK_TIMEOUT) return false;
        if (result == VK_SUBOPTIMAL_KHR) resize = true;
        else Check(result, "vkAcquireNextImageKHR");

        const auto& image = images.at(index);
        const VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                             VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
        Check(vkResetCommandBuffer(commands, 0), "vkResetCommandBuffer");
        Check(vkBeginCommandBuffer(commands, &begin), "vkBeginCommandBuffer");
        VkClearValue clear{};
        clear.color = {{0.015f, 0.028f, 0.054f, 1.0f}};
        VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        pass.renderPass = renderPass;
        pass.framebuffer = image.framebuffer;
        pass.renderArea = {{0, 0}, extent};
        pass.clearValueCount = 1;
        pass.pClearValues = &clear;
        vkCmdBeginRenderPass(commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, useXenos ? xenosPipeline : pipeline);
        if (useXenos)
        {
            struct PixelState
            {
                uint32_t alphaFunction;
                float alphaReference;
                float colorScale;
                uint32_t gammaTarget;
            } state{7, 0.0f, 1.0f, 0};
            static_assert(sizeof(PixelState) == vk::bindings::kPixelPushBytes);
            vkCmdPushConstants(commands, layout, VK_SHADER_STAGE_FRAGMENT_BIT,
                               vk::bindings::kPixelPushOffset, sizeof(state), &state);
        }
        vkCmdDraw(commands, 3, 1, 0, 0);
        vkCmdEndRenderPass(commands);
        Check(vkEndCommandBuffer(commands), "vkEndCommandBuffer");
        Check(vkResetFences(device, 1, &finished), "vkResetFences");

        const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &acquired;
        submit.pWaitDstStageMask = &stage;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &commands;
        submit.signalSemaphoreCount = 1;
        submit.pSignalSemaphores = &image.presented;
        Check(vkQueueSubmit(queue, 1, &submit, finished), "vkQueueSubmit");

        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.waitSemaphoreCount = 1;
        present.pWaitSemaphores = &image.presented;
        present.swapchainCount = 1;
        present.pSwapchains = &swapchain;
        present.pImageIndices = &index;
        result = vkQueuePresentKHR(queue, &present);
        if (result == VK_ERROR_OUT_OF_DATE_KHR) { resize = true; return false; }
        if (result == VK_SUBOPTIMAL_KHR) resize = true;
        else Check(result, "vkQueuePresentKHR");
        return true;
    }
};

ios_host::Triangle::Triangle(const void* metalLayer, const std::filesystem::path& resources,
                            const std::filesystem::path& cacheDirectory)
    : state_(std::make_unique<State>())
{
    state_->resources = resources;
    state_->CreateInstance(metalLayer);
    state_->CreateDevice();
    state_->CreateCommands();
    state_->CreateCache(cacheDirectory);
}

ios_host::Triangle::~Triangle() = default;

bool ios_host::Triangle::Draw(uint32_t width, uint32_t height) { return state_->Draw(width, height); }

std::string ios_host::Triangle::DeviceDescription() const
{
    const auto& p = state_->properties;
    return std::string(p.deviceName) + " | Vulkan " + std::to_string(VK_VERSION_MAJOR(p.apiVersion)) +
           "." + std::to_string(VK_VERSION_MINOR(p.apiVersion)) + " | driver " + std::to_string(p.driverVersion);
}

void ios_host::Triangle::Suspend()
{
    Check(vkDeviceWaitIdle(state_->device), "vkDeviceWaitIdle");
}

std::string ios_host::Triangle::UseXenosFragment(bool enabled)
{
    if (enabled && !state_->xenosPipeline)
        return state_->xenosError.empty() ? "Pipeline todavía no preparado" : state_->xenosError;
    state_->useXenos = enabled;
    return {};
}

bool ios_host::Triangle::UsingXenosFragment() const { return state_->useXenos; }

std::string ios_host::Triangle::Capabilities() const { return state_->capabilities; }
