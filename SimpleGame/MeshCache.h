#pragma once

#include "Dependencies/glew.h"
#include <array>

namespace prototype
{
    enum class PrimitiveMesh
    {
        Triangle,
        Quad,
        Disc,
        Ring,
        Count
    };

    struct MeshRange
    {
        GLint first = 0;
        GLsizei count = 0;
    };

    // Immutable unit meshes share one static GPU buffer for the lifetime of the context.
    class MeshCache
    {
    public:
        MeshCache() = default;
        MeshCache(const MeshCache&) = delete;
        MeshCache& operator=(const MeshCache&) = delete;
        bool Initialize();
        void Shutdown();
        void BindVertexLayout() const;
        const MeshRange& Get(PrimitiveMesh mesh) const;

    private:
        struct Vertex
        {
            float u, v, edge;
        };

        GLuint buffer = 0;
        std::array<MeshRange, static_cast<std::size_t>(PrimitiveMesh::Count)> ranges{};
    };
}
