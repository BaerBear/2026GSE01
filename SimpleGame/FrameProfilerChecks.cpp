#include "FrameProfiler.h"
#include "Prototype.h"
#include <iostream>

int RunFrameProfilerChecks()
{
    using namespace prototype;
    auto& profiler = FrameProfiler::Get();
    int failures = 0;
    auto check = [&](bool value, const char* label)
    {
        std::cout << (value ? "PASS: " : "FAIL: ") << label << '\n';
        if (!value)
            ++failures;
    };
    profiler.Reset();
    profiler.CountPostDrawCall();
    check(profiler.Counters().DrawCalls() == 0, "submissions outside a frame are ignored");
    profiler.BeginFrame();
    profiler.CountMeshDrawCall(0, 10);
    profiler.CountMeshDrawCall(0, 20);
    profiler.CountMeshDrawCall(1, 5);
    profiler.CountPostDrawCall();
    profiler.CountTextDrawCall(2);
    profiler.CountTextRequest(true);
    profiler.CountTextRequest(false);
    profiler.QueuePrimitive(0, false, true, false, false);
    profiler.QueuePrimitive(1, false, true, false, false);
    profiler.Flush(FlushReason::Explicit, 112, 1024);
    profiler.TextUpload(256);
    profiler.TextEvicted(1);
    const auto snapshot = profiler.Counters();
    check(snapshot.DrawCalls() == 5 && snapshot.meshDraws == 3 && snapshot.postDraws == 1 &&
              snapshot.textDraws == 1,
          "draw total equals mesh plus post plus text API calls");
    check(snapshot.meshInstances == 35 && snapshot.UniqueMeshes() == 2 &&
              snapshot.textInstances == 2,
          "instance counts do not inflate drawcall count");
    check(snapshot.textRequests == 2 && snapshot.textCacheHits == 1 &&
              snapshot.textCacheMisses == 1,
          "text requests and cache results are counted separately");
    check(snapshot.legacyBatches == 2 && snapshot.uploadBytes == 112 &&
              snapshot.bufferGrowthBytes == 1024 && snapshot.textUploadBytes == 256 &&
              snapshot.textEvictions == 1 && snapshot.flushes[0] == 1,
          "batch break and upload counters stay separate from geometry creation");
    profiler.EndRendering();
    profiler.EndFrame();
    profiler.CountPostDrawCall();
    check(profiler.Counters().DrawCalls() == 5, "ended frame cannot receive additional calls");
    profiler.BeginFrame();
    check(profiler.Counters().DrawCalls() == 0 && profiler.Counters().meshInstances == 0 &&
              profiler.Counters().UniqueMeshes() == 0 && profiler.Counters().textRequests == 0,
          "next frame resets all per-frame counters");
    profiler.CountModelDrawCall(true, 500, 33 * 64);
    profiler.CountModelDrawCall(false, 100, 0);
    check(profiler.Counters().DrawCalls() == 2 && profiler.Counters().meshDraws == 2 &&
              profiler.Counters().modelDraws == 2 && profiler.Counters().skinnedDraws == 1 &&
              profiler.Counters().modelVertices == 600 &&
              profiler.Counters().skinUploadBytes == 33 * 64,
          "GPU model submissions count once and track bone palette bytes separately");
    profiler.Reset();
    return failures ? 1 : 0;
}
