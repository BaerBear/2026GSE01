#include "FrameProfiler.h"
#include "PerformanceLog.h"
#include <cstdio>
#include <iomanip>
#include <locale>
#include <sstream>

namespace prototype
{

    bool FrameProfiler::InitializeLogging()
    {
        return PerformanceLog::Get().Initialize(
            "frame,frame_interval_ms,update_cpu_ms,render_submit_cpu_ms,swap_cpu_ms,world_cpu_ms,post_cpu_ms,ui_cpu_ms,"
            "draw_total,draw_mesh,draw_post,draw_text,mesh_instances,text_instances,legacy_canvas_batches,"
            "texture_batch_breaks,mesh_batch_breaks,instance_upload_bytes,instance_buffer_growth_bytes,"
            "text_requests,text_hits,text_misses,text_upload_bytes,text_evicted,"
            "triangle_instances,quad_instances,disc_instances,ring_instances,"
            "flush_explicit,flush_output_mode,flush_text_miss,flush_text_eviction,flush_strategy_change,flush_model_boundary,"
            "mesh_builds_total,mesh_disk_loads_total,static_mesh_upload_bytes_total,"
            "actors,chunks,enemies,projectiles,drops,unified,hdr,bloom,edge_blur,log_rows_dropped_total,"
            "model_draws,skinned_draws,model_vertices,skin_palette_upload_bytes");
    }

    void FrameProfiler::EndRendering()
    {
        if (frameOpen)
            renderEnd = Clock::now();
    }

    void FrameProfiler::CpuTime(CpuStage stage, double ms)
    {
        if (stage == CpuStage::Update)
        {
            pendingUpdateMs += ms;
            return;
        }
        if (!frameOpen)
            return;
        if (stage == CpuStage::World)
            counters.worldMs += ms;
        if (stage == CpuStage::Post)
            counters.postMs += ms;
        if (stage == CpuStage::UI)
            counters.uiMs += ms;
    }

    void FrameProfiler::QueuePrimitive(
        unsigned kind, bool text, bool legacyBatch, bool textureBreak, bool meshBreak)
    {
        if (!frameOpen)
            return;
        if (!text && kind < counters.primitiveInstances.size())
            ++counters.primitiveInstances[kind];
        counters.legacyBatches += legacyBatch;
        counters.textureBreaks += textureBreak;
        counters.meshBreaks += meshBreak;
    }

    void FrameProfiler::Flush(FlushReason reason, std::uint64_t bytes, std::uint64_t growthBytes)
    {
        if (!frameOpen)
            return;
        ++counters.flushes[static_cast<std::size_t>(reason)];
        counters.uploadBytes += bytes;
        counters.bufferGrowthBytes += growthBytes;
    }

    void FrameProfiler::TextUpload(std::uint64_t bytes)
    {
        if (frameOpen)
            counters.textUploadBytes += bytes;
    }

    void FrameProfiler::TextEvicted(std::uint64_t count)
    {
        if (frameOpen)
            counters.textEvictions += count;
    }

    void FrameProfiler::MeshBuilt()
    {
        ++meshBuilds;
    }

    void FrameProfiler::MeshLoaded()
    {
        ++meshLoads;
    }

    void FrameProfiler::StaticMeshUpload(std::uint64_t bytes)
    {
        staticUploadBytes += bytes;
    }

    void FrameProfiler::SceneState(std::uint64_t actors,
                                   std::uint64_t chunks,
                                   std::uint64_t enemies,
                                   std::uint64_t projectiles,
                                   std::uint64_t drops,
                                   bool unified,
                                   bool hdr,
                                   bool bloom,
                                   bool edgeBlur)
    {
        counters.actors = actors;
        counters.chunks = chunks;
        counters.enemies = enemies;
        counters.projectiles = projectiles;
        counters.drops = drops;
        counters.unified = unified;
        counters.hdr = hdr;
        counters.bloom = bloom;
        counters.edgeBlur = edgeBlur;
    }

    unsigned FrameCounters::UniqueMeshes() const
    {
        unsigned count = 0;
        for (auto bits = meshKinds; bits; bits >>= 1)
            count += unsigned(bits & 1);
        return count;
    }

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
        counters = FrameCounters{};
        counters.updateMs = pendingUpdateMs;
        pendingUpdateMs = 0;
        frameStart = Clock::now();
        renderEnd = frameStart;
        frameOpen = true;
    }

    void FrameProfiler::CountMeshDrawCall(unsigned meshKind, std::uint64_t instances)
    {
        if (!frameOpen)
            return;
        ++counters.meshDraws;
        counters.meshInstances += instances;
        if (meshKind < 64)
            counters.meshKinds |= std::uint64_t(1) << meshKind;
    }

    void FrameProfiler::CountPostDrawCall()
    {
        if (frameOpen)
            ++counters.postDraws;
    }

    void FrameProfiler::CountModelDrawCall(bool skinned,
                                           std::uint64_t vertices,
                                           std::uint64_t boneBytes)
    {
        if (!frameOpen)
            return;
        CountMeshDrawCall(4, 1);
        ++counters.modelDraws;
        counters.skinnedDraws += skinned ? 1 : 0;
        counters.modelVertices += vertices;
        counters.skinUploadBytes += boneBytes;
    }

    void FrameProfiler::CountTextDrawCall(std::uint64_t instances)
    {
        if (!frameOpen)
            return;
        ++counters.textDraws;
        counters.textInstances += instances;
    }

    void FrameProfiler::CountTextRequest(bool cacheHit)
    {
        if (!frameOpen)
            return;
        ++counters.textRequests;
        if (cacheHit)
            ++counters.textCacheHits;
        else
            ++counters.textCacheMisses;
    }

    void FrameProfiler::EndFrame()
    {
        if (!frameOpen)
            return;
        frameOpen = false;
        const auto draws = counters.DrawCalls();
        ++frameCount;
        ++completedFrames;

        const auto now = Clock::now();
        const double elapsedMs = std::chrono::duration<double, std::milli>(
                                     now - (hasPrevious ? previousEnd : frameStart))
                                     .count();
        previousEnd = now;
        hasPrevious = true;
        if (PerformanceLog::Get().Enabled())
        {
            std::ostringstream row;
            row.imbue(std::locale::classic());
            row << std::fixed << std::setprecision(4) << completedFrames << ',' << elapsedMs << ','
                << counters.updateMs << ','
                << std::chrono::duration<double, std::milli>(renderEnd - frameStart).count() << ','
                << std::chrono::duration<double, std::milli>(now - renderEnd).count() << ','
                << counters.worldMs << ',' << counters.postMs << ',' << counters.uiMs << ','
                << draws << ',' << counters.meshDraws << ',' << counters.postDraws << ','
                << counters.textDraws << ',' << counters.meshInstances << ','
                << counters.textInstances << ',' << counters.legacyBatches << ','
                << counters.textureBreaks << ',' << counters.meshBreaks << ','
                << counters.uploadBytes << ',' << counters.bufferGrowthBytes << ','
                << counters.textRequests << ',' << counters.textCacheHits << ','
                << counters.textCacheMisses << ',' << counters.textUploadBytes << ','
                << counters.textEvictions;
            for (auto value : counters.primitiveInstances)
                row << ',' << value;
            for (auto value : counters.flushes)
                row << ',' << value;
            row << ',' << meshBuilds << ',' << meshLoads << ',' << staticUploadBytes << ','
                << counters.actors << ',' << counters.chunks << ',' << counters.enemies << ','
                << counters.projectiles << ',' << counters.drops << ',' << counters.unified << ','
                << counters.hdr << ',' << counters.bloom << ',' << counters.edgeBlur << ','
                << PerformanceLog::Get().DroppedRows() << ',' << counters.modelDraws << ','
                << counters.skinnedDraws << ',' << counters.modelVertices << ','
                << counters.skinUploadBytes;
            PerformanceLog::Get().Frame(row.str());
        }
        const double seconds = std::chrono::duration<double>(now - intervalStart).count();
        if (seconds < 1.0)
            return;
        auto number = [](std::uint64_t value)
        {
            return static_cast<unsigned long long>(value);
        };
        std::printf(
            "[Perf] Frame=%llu | FPS=%.1f | Draw=%llu | Mesh=%llu | Post=%llu | Text=%llu\n",
            number(completedFrames),
            double(frameCount) / seconds,
            number(draws),
            number(counters.meshInstances),
            number(counters.postDraws),
            number(counters.textDraws));
        std::fflush(stdout);
        intervalStart = now;
        frameCount = 0;
    }

    void FrameProfiler::Reset()
    {
        measuring = frameOpen = false;
        hasPrevious = false;
        pendingUpdateMs = 0;
        counters = FrameCounters{};
        frameCount = 0;
        // completedFrames is a lifetime frame number, even after window visibility resets.
    }
}
