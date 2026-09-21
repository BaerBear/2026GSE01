#pragma once

#include <chrono>
#include <cstdint>

namespace prototype
{
    // Render-thread only. Counts GL draw submissions, not objects or instances.
    class FrameProfiler
    {
    public:
        static FrameProfiler& Get();
        void BeginFrame();
        void CountDrawCall();
        void EndFrame();
        void Reset();

    private:
        FrameProfiler() = default;
        using Clock = std::chrono::steady_clock;
        Clock::time_point intervalStart{};
        bool measuring = false;
        bool frameOpen = false;
        std::uint64_t frameDrawCalls = 0;
        std::uint64_t frameCount = 0;
        std::uint64_t totalDrawCalls = 0;
        std::uint64_t minimumDrawCalls = 0;
        std::uint64_t maximumDrawCalls = 0;
    };
}
