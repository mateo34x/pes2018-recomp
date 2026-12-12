// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bindings.h"
#include <vulkan/vulkan.h>

namespace vk::bindings
{
    struct DescriptorLimit
    {
        const char* name = nullptr;
        uint32_t available = 0;
        uint32_t required = 0;
        explicit operator bool() const { return name != nullptr; }
    };

    inline DescriptorLimit FixedLayoutLimit(const VkPhysicalDeviceLimits& limits)
    {
        const DescriptorLimit checks[] = {
            {"maxPerStageDescriptorSamplers", limits.maxPerStageDescriptorSamplers, kTextureSlots},
            {"maxPerStageDescriptorSampledImages", limits.maxPerStageDescriptorSampledImages, kTextureSlots},
            {"maxDescriptorSetSamplers", limits.maxDescriptorSetSamplers, kTextureSlots},
            {"maxDescriptorSetSampledImages", limits.maxDescriptorSetSampledImages, kTextureSlots},
            {"maxPerStageResources", limits.maxPerStageResources, kTextureSlots + kConstantBlocks + 1},
        };
        for (const auto& limit : checks)
            if (limit.available < limit.required) return limit;
        return {};
    }
}
