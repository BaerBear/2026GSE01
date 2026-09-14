#include "stdafx.h"
#include "MeshCache.h"
#include <cmath>
#include <iostream>
#include <vector>

namespace prototype
{
    bool MeshCache::Initialize()
    {
        if (buffer)
            return true;

        std::vector<Vertex> vertices;
        auto begin = [&](PrimitiveMesh mesh)
        {
            ranges[static_cast<std::size_t>(mesh)].first = static_cast<GLint>(vertices.size());
        };
        auto end = [&](PrimitiveMesh mesh)
        {
            auto& range = ranges[static_cast<std::size_t>(mesh)];
            range.count = static_cast<GLsizei>(vertices.size()) - range.first;
        };

        begin(PrimitiveMesh::Triangle);
        vertices.insert(vertices.end(), {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}});
        end(PrimitiveMesh::Triangle);

        begin(PrimitiveMesh::Quad);
        vertices.insert(vertices.end(),
                        {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 0, 0}, {1, 1, 0}, {0, 1, 0}});
        end(PrimitiveMesh::Quad);

        begin(PrimitiveMesh::Disc);
        for (int i = 0; i < 24; ++i)
        {
            const float a = i * 6.2831853f / 24;
            const float b = (i + 1) * 6.2831853f / 24;
            vertices.push_back({.5f, .5f, 0});
            vertices.push_back({.5f + .5f * std::cos(a), .5f + .5f * std::sin(a), 0});
            vertices.push_back({.5f + .5f * std::cos(b), .5f + .5f * std::sin(b), 0});
        }
        end(PrimitiveMesh::Disc);

        begin(PrimitiveMesh::Ring);
        for (int i = 0; i < 64; ++i)
        {
            const float a = i * 6.2831853f / 64;
            const float b = (i + 1) * 6.2831853f / 64;
            Vertex ao = {.5f + .5f * std::cos(a), .5f + .5f * std::sin(a), 1};
            Vertex ai = {ao.u, ao.v, -1};
            Vertex bo = {.5f + .5f * std::cos(b), .5f + .5f * std::sin(b), 1};
            Vertex bi = {bo.u, bo.v, -1};
            vertices.insert(vertices.end(), {ao, bo, bi, ao, bi, ai});
        }
        end(PrimitiveMesh::Ring);

        glGenBuffers(1, &buffer);
        if (!buffer)
            return false;
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        const auto bytes = static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex));
        glBufferData(GL_ARRAY_BUFFER, bytes, vertices.data(), GL_STATIC_DRAW);
        GLint uploaded = 0;
        glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &uploaded);
        if (uploaded != bytes)
        {
            std::cerr << "Mesh cache allocation failed.\n";
            Shutdown();
            return false;
        }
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
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
        glVertexAttribDivisor(0, 0);
    }

    const MeshRange& MeshCache::Get(PrimitiveMesh mesh) const
    {
        return ranges[static_cast<std::size_t>(mesh)];
    }
}
