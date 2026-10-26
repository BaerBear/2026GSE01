#pragma once

#include <chrono>
#include <cstdint>
#include <array>

namespace prototype
{
    enum class CpuStage
    {
        Update,
        World,
        Post,
        UI
    };
    enum class FlushReason
    {
        Explicit,
        OutputMode,
        TextMiss,
        TextEviction,
        StrategyChange,
        ModelBoundary,
        Count
    };

    struct FrameCounters
    {
        std::uint64_t meshDraws = 0;
        std::uint64_t postDraws = 0;
        std::uint64_t textDraws = 0;
        std::uint64_t meshInstances = 0;
        std::uint64_t meshKinds = 0; // Bit mask of non-text primitive mesh types used this frame.
        std::uint64_t textInstances = 0;
        std::uint64_t modelDraws = 0, skinnedDraws = 0, modelVertices = 0, skinUploadBytes = 0;
        std::uint64_t textRequests = 0;
        std::uint64_t textCacheHits = 0;
        std::uint64_t textCacheMisses = 0;
        std::uint64_t legacyBatches = 0;
        std::uint64_t textureBreaks = 0, meshBreaks = 0;
        std::uint64_t uploadBytes = 0, bufferGrowthBytes = 0;
        std::uint64_t textUploadBytes = 0, textEvictions = 0;
        std::array<std::uint64_t, 4> primitiveInstances{};
        std::array<std::uint64_t, static_cast<std::size_t>(FlushReason::Count)> flushes{};
        double updateMs = 0, worldMs = 0, postMs = 0, uiMs = 0;
        std::uint64_t actors = 0, chunks = 0, enemies = 0, projectiles = 0, drops = 0;
        bool unified = true, hdr = false, bloom = false, edgeBlur = false;

        std::uint64_t DrawCalls() const
        {
            return meshDraws + postDraws + textDraws;
        }

        unsigned UniqueMeshes() const;
    };

    // Render-thread only. Counts GL draw submissions, not objects or instances.
    class FrameProfiler
    {
    public:
        static FrameProfiler& Get();
        void BeginFrame();
        void CountMeshDrawCall(unsigned meshKind, std::uint64_t instances);
        void CountModelDrawCall(bool skinned, std::uint64_t vertices, std::uint64_t boneBytes);
        void CountPostDrawCall();
        void CountTextDrawCall(std::uint64_t instances);
        void CountTextRequest(bool cacheHit);
        bool InitializeLogging();
        void EndRendering();
        void CpuTime(CpuStage stage, double milliseconds);
        void QueuePrimitive(
            unsigned kind, bool text, bool legacyBatch, bool textureBreak, bool meshBreak);
        void Flush(FlushReason reason, std::uint64_t bytes, std::uint64_t growthBytes);
        void TextUpload(std::uint64_t bytes);
        void TextEvicted(std::uint64_t count);
        void MeshBuilt();
        void MeshLoaded();
        void StaticMeshUpload(std::uint64_t bytes);
        void SceneState(std::uint64_t actors,
                        std::uint64_t chunks,
                        std::uint64_t enemies,
                        std::uint64_t projectiles,
                        std::uint64_t drops,
                        bool unified,
                        bool hdr,
                        bool bloom,
                        bool edgeBlur);
        void EndFrame();
        void Reset();

        const FrameCounters& Counters() const
        {
            return counters;
        }

    private:
        FrameProfiler() = default;
        using Clock = std::chrono::steady_clock;
        Clock::time_point intervalStart{};
        Clock::time_point frameStart{}, renderEnd{}, previousEnd{};
        double pendingUpdateMs = 0;
        bool hasPrevious = false;
        std::uint64_t meshBuilds = 0, meshLoads = 0, staticUploadBytes = 0;
        bool measuring = false;
        bool frameOpen = false;
        FrameCounters counters;
        std::uint64_t completedFrames = 0;
        std::uint64_t frameCount = 0;
    };

    class ScopedCpuTime
    {
    public:
        explicit ScopedCpuTime(CpuStage stage)
            : stage(stage), start(std::chrono::steady_clock::now())
        {
        }

        ~ScopedCpuTime()
        {
            FrameProfiler::Get().CpuTime(
                stage,
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                    .count());
        }

    private:
        CpuStage stage;
        std::chrono::steady_clock::time_point start;
    };
}
