#include "stdafx.h"
#include "MeshCache.h"
#include "RuntimeFiles.h"
#include "PerformanceLog.h"
#include "FrameProfiler.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fstream>
#include <cmath>
#include <iostream>
#include <vector>

namespace prototype
{
    bool MeshCache::Initialize()
    {
        if (buffer)
            return true;

        MeshAsset asset;
        std::string status = "cache_missing";
        const auto directory = RuntimeDirectory(L"mesh_cache");
        const auto path =
            directory.empty() ? std::wstring() : directory + L"\\primitive_meshes_v1.bin";
        bool loaded = false;
        if (!path.empty())
        {
            std::ifstream input(path.c_str(), std::ios::binary);
            if (input)
                loaded = asset.Read(input, status);
        }
        if (loaded)
        {
            FrameProfiler::Get().MeshLoaded();
            PerformanceLog::Get().Event("mesh_cache disk_hit checksum=" +
                                        std::to_string(asset.Checksum()));
        }
        else
        {
            asset = MeshAsset::Generate();
            FrameProfiler::Get().MeshBuilt();
            PerformanceLog::Get().Event("mesh_cache generated reason=" + status);
            if (!asset.Valid())
                return false;
            if (!path.empty())
            {
                const auto temporary =
                    path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
                std::ofstream output(temporary.c_str(), std::ios::binary | std::ios::trunc);
                bool saved = asset.Write(output);
                output.flush();
                saved = saved && bool(output);
                output.close();
                saved = saved && !output.fail();
                saved = saved && MoveFileExW(temporary.c_str(),
                                             path.c_str(),
                                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
                if (!saved)
                    DeleteFileW(temporary.c_str()); // Only this generated temporary cache.
                PerformanceLog::Get().Event(saved ? "mesh_cache saved"
                                                  : "mesh_cache save_failed_using_memory");
            }
            else
                PerformanceLog::Get().Event("mesh_cache directory_unavailable_using_memory");
        }
        for (std::size_t i = 0; i < ranges.size(); ++i)
        {
            ranges[i].first = static_cast<GLint>(asset.ranges[i].first);
            ranges[i].count = static_cast<GLsizei>(asset.ranges[i].count);
        }
        const auto& vertices = asset.vertices;

        glGenBuffers(1, &buffer);
        if (!buffer)
            return false;
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        const auto bytes = static_cast<GLsizeiptr>(vertices.size() * sizeof(MeshVertex));
        glBufferData(GL_ARRAY_BUFFER, bytes, vertices.data(), GL_STATIC_DRAW);
        GLint uploaded = 0;
        glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &uploaded);
        if (uploaded != bytes)
        {
            std::cerr << "Mesh cache allocation failed.\n";
            Shutdown();
            return false;
        }
        FrameProfiler::Get().StaticMeshUpload(static_cast<std::uint64_t>(bytes));
        PerformanceLog::Get().Event("mesh_cache gpu_upload bytes=" + std::to_string(bytes) +
                                    " vertices=" + std::to_string(vertices.size()) +
                                    " buffers=1 types=4");
        return true;
    }

    void MeshCache::Shutdown()
    {
        if (buffer)
            glDeleteBuffers(1, &buffer);
        buffer = 0;
        ranges = {};
    }

    void MeshCache::BindVertexLayout() const
    {
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(MeshVertex), nullptr);
        glVertexAttribDivisor(0, 0);
    }

    const MeshRange& MeshCache::Get(PrimitiveMesh mesh) const
    {
        return ranges[static_cast<std::size_t>(mesh)];
    }
}
