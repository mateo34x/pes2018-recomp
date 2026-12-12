// SPDX-License-Identifier: GPL-3.0-only
#include "platform.h"

#include <chrono>
#include <future>
#include <limits>
#include <memory>
#include <pthread.h>

namespace
{
    struct Sample
    {
        uint32_t id;
        size_t stack;
        bool main;
    };

    void ReadThread(void* opaque)
    {
        std::unique_ptr<std::promise<Sample>> result(static_cast<std::promise<Sample>*>(opaque));
        size_t stack = 0;
#if defined(__APPLE__)
        stack = pthread_get_stacksize_np(pthread_self());
#elif defined(__linux__)
        pthread_attr_t attributes;
        if (pthread_getattr_np(pthread_self(), &attributes) == 0)
        {
            pthread_attr_getstacksize(&attributes, &stack);
            pthread_attr_destroy(&attributes);
        }
#endif
        result->set_value({platform::ThreadId(), stack, platform::IsMainThread()});
    }
}

int main()
{
    using namespace std::chrono_literals;

    platform::Initialise();
    const uint32_t mainId = platform::ThreadId();
    if (!mainId || !platform::IsMainThread()) return 1;
    if (platform::StartThread(ReadThread, nullptr, std::numeric_limits<size_t>::max(), "overflow"))
        return 2;

    constexpr size_t Requested = 4 * 1024 * 1024 + 17;
    auto* completion = new std::promise<Sample>();
    auto ready = completion->get_future();
    if (!platform::StartThread(ReadThread, completion, Requested, "guest test"))
    {
        delete completion;
        return 3;
    }
    if (ready.wait_for(5s) != std::future_status::ready) return 4;
    const auto sample = ready.get();
    return sample.stack >= Requested && !sample.main && sample.id && sample.id != mainId ? 0 : 5;
}
