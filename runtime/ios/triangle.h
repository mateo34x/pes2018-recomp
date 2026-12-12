// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace ios_host
{
    class Triangle
    {
    public:
        Triangle(const void* metalLayer, const std::filesystem::path& resources,
                 const std::filesystem::path& cacheDirectory);
        ~Triangle();
        Triangle(const Triangle&) = delete;
        Triangle& operator=(const Triangle&) = delete;

        bool Draw(uint32_t width, uint32_t height);
        void Suspend();
        // Selects the translated pixel pipeline after a successful first frame.
        std::string UseXenosFragment(bool enabled);
        bool UsingXenosFragment() const;
        std::string DeviceDescription() const;
        std::string Capabilities() const;
    private:
        struct State;
        std::unique_ptr<State> state_;
    };
}
