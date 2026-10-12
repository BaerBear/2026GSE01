#pragma once
#include <array>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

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

    struct MeshVertex
    {
        float u, v, edge;
    };

    struct MeshSpan
    {
        std::uint32_t first = 0, count = 0;
    };

    // CPU-side, GL-independent, versioned source for the immutable GPU mesh cache.
    struct MeshAsset
    {
        std::vector<MeshVertex> vertices;
        std::array<MeshSpan, static_cast<std::size_t>(PrimitiveMesh::Count)> ranges{};
        static MeshAsset Generate();
        bool Read(std::istream& input, std::string& reason);
        bool Write(std::ostream& output) const;
        bool Valid() const;
        std::uint32_t Checksum() const;
    };
}
