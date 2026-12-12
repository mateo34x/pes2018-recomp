// SPDX-License-Identifier: GPL-3.0-only
#include "gpu/vulkan/descriptor_limits.h"

#include <cstring>

int main()
{
    using vk::bindings::FixedLayoutLimit;
    VkPhysicalDeviceLimits limits{};
    limits.maxPerStageDescriptorSamplers = 16;
    limits.maxPerStageDescriptorSampledImages = 64;
    limits.maxDescriptorSetSamplers = 96;
    limits.maxDescriptorSetSampledImages = 128;
    limits.maxPerStageResources = 128;
    const auto sampler = FixedLayoutLimit(limits);
    if (!sampler || std::strcmp(sampler.name, "maxPerStageDescriptorSamplers") != 0 ||
        sampler.available != 16 || sampler.required != 32) return 1;

    limits.maxPerStageDescriptorSamplers = 32;
    limits.maxPerStageResources = 37;
    const auto resources = FixedLayoutLimit(limits);
    if (!resources || std::strcmp(resources.name, "maxPerStageResources") != 0 || resources.required != 38) return 1;
    limits.maxPerStageResources = 38;
    return FixedLayoutLimit(limits) ? 1 : 0;
}
