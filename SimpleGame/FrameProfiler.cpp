#include "FrameProfiler.h"
#include <algorithm>
#include <cstdio>

namespace prototype
{
    FrameProfiler& FrameProfiler::Get()
    {
        static FrameProfiler profiler;
        return profiler;
    }

    void FrameProfiler::BeginFrame()
    {
        if (!measuring)
        {
            intervalStart = Clock::now();
            measuring = true;
        }
        frameDrawCalls = 0;
        frameOpen = true;
    }

    void FrameProfiler::CountDrawCall()
    {
        // Initialization and other submissions outside Display are not rendered frames.
        if (frameOpen)
            ++frameDrawCalls;
    }

    void FrameProfiler::EndFrame()
    {
        if (!frameOpen)
            return;
        frameOpen = false;
        minimumDrawCalls =
            frameCount == 0 ? frameDrawCalls : (std::min)(minimumDrawCalls, frameDrawCalls);
        maximumDrawCalls = (std::max)(maximumDrawCalls, frameDrawCalls);
        totalDrawCalls += frameDrawCalls;
        ++frameCount;

        const auto now = Clock::now();
        const double seconds = std::chrono::duration<double>(now - intervalStart).count();
        if (seconds < 1.0)
            return;
        std::printf(
            "[Performance] FPS: %.1f | drawcalls/frame: last=%llu avg=%.1f min=%llu max=%llu | frames=%llu\n",
            double(frameCount) / seconds,
            static_cast<unsigned long long>(frameDrawCalls),
            double(totalDrawCalls) / double(frameCount),
            static_cast<unsigned long long>(minimumDrawCalls),
            static_cast<unsigned long long>(maximumDrawCalls),
            static_cast<unsigned long long>(frameCount));
        std::fflush(stdout);
        intervalStart = now;
        frameCount = totalDrawCalls = minimumDrawCalls = maximumDrawCalls = 0;
    }

    void FrameProfiler::Reset()
    {
        measuring = frameOpen = false;
        frameDrawCalls = frameCount = totalDrawCalls = minimumDrawCalls = maximumDrawCalls = 0;
    }
}
