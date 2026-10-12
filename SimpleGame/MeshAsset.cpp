#include "MeshAsset.h"
#include <cmath>
#include <cstring>
#include <istream>
#include <ostream>
#include <utility>

namespace prototype
{
    namespace
    {
        constexpr std::uint32_t Version = 1;
        constexpr std::uint32_t VertexCount = 465;
        constexpr std::uint32_t Counts[] = {3, 6, 72, 384};
        const char Magic[8] = {'G', 'S', 'E', 'M', 'E', 'S', 'H', '1'};

        template <class T> bool ReadValue(std::istream& in, T& value)
        {
            return bool(in.read(reinterpret_cast<char*>(&value), sizeof(value)));
        }

        template <class T> void WriteValue(std::ostream& out, const T& value)
        {
            out.write(reinterpret_cast<const char*>(&value), sizeof(value));
        }
    }

    MeshAsset MeshAsset::Generate()
    {
        MeshAsset asset;
        auto& vertices = asset.vertices;
        auto& ranges = asset.ranges;
        auto begin = [&](PrimitiveMesh mesh)
        {
            ranges[static_cast<std::size_t>(mesh)].first =
                static_cast<std::uint32_t>(vertices.size());
        };
        auto end = [&](PrimitiveMesh mesh)
        {
            auto& range = ranges[static_cast<std::size_t>(mesh)];
            range.count = static_cast<std::uint32_t>(vertices.size()) - range.first;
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
            MeshVertex ao = {.5f + .5f * std::cos(a), .5f + .5f * std::sin(a), 1};
            MeshVertex ai = {ao.u, ao.v, -1};
            MeshVertex bo = {.5f + .5f * std::cos(b), .5f + .5f * std::sin(b), 1};
            MeshVertex bi = {bo.u, bo.v, -1};
            vertices.insert(vertices.end(), {ao, bo, bi, ao, bi, ai});
        }
        end(PrimitiveMesh::Ring);


        return asset;
    }

    bool MeshAsset::Valid() const
    {
        if (vertices.size() != VertexCount)
            return false;
        std::uint32_t first = 0;
        for (std::size_t i = 0; i < ranges.size(); ++i)
        {
            if (ranges[i].first != first || ranges[i].count != Counts[i])
                return false;
            for (std::uint32_t n = first; n < first + Counts[i]; ++n)
            {
                const auto& v = vertices[n];
                if (!std::isfinite(v.u) || !std::isfinite(v.v) || !std::isfinite(v.edge) ||
                    v.u < 0 || v.u > 1 || v.v < 0 || v.v > 1 ||
                    (i == 3 ? (v.edge != -1 && v.edge != 1) : v.edge != 0))
                    return false;
            }
            first += Counts[i];
        }
        return true;
    }

    std::uint32_t MeshAsset::Checksum() const
    {
        std::uint32_t hash = 2166136261u;
        auto word = [&](std::uint32_t bits)
        {
            for (int byte = 0; byte < 4; ++byte)
            {
                hash ^= (bits >> (byte * 8)) & 255;
                hash *= 16777619u;
            }
        };
        for (const auto& range : ranges)
        {
            word(range.first);
            word(range.count);
        }
        for (const auto& v : vertices)
            for (float value : {v.u, v.v, v.edge})
            {
                std::uint32_t bits = 0;
                static_assert(sizeof(value) == sizeof(bits), "32-bit float cache format required");
                std::memcpy(&bits, &value, sizeof(bits));
                word(bits);
            }
        return hash;
    }

    bool MeshAsset::Read(std::istream& input, std::string& reason)
    {
        reason = "invalid_header";
        char magic[8]{};
        std::uint32_t version = 0, endian = 0, count = 0, checksum = 0;
        if (!input.read(magic, sizeof(magic)) || std::memcmp(magic, Magic, sizeof(Magic)) ||
            !ReadValue(input, version) || version != Version || !ReadValue(input, endian) ||
            endian != 0x01020304u || !ReadValue(input, count) || count != VertexCount ||
            !ReadValue(input, checksum))
            return false;
        MeshAsset loaded;
        loaded.vertices.resize(count); // Validated fixed maximum before allocating.
        reason = "truncated_payload";
        for (auto& range : loaded.ranges)
            if (!ReadValue(input, range.first) || !ReadValue(input, range.count))
                return false;
        for (auto& v : loaded.vertices)
            if (!ReadValue(input, v.u) || !ReadValue(input, v.v) || !ReadValue(input, v.edge))
                return false;
        reason = "invalid_payload_or_checksum";
        if (!loaded.Valid() || loaded.Checksum() != checksum ||
            input.peek() != std::char_traits<char>::eof())
            return false;
        *this = std::move(loaded);
        reason = "disk_hit";
        return true;
    }

    bool MeshAsset::Write(std::ostream& output) const
    {
        if (!Valid())
            return false;
        output.write(Magic, sizeof(Magic));
        WriteValue(output, Version);
        WriteValue(output, std::uint32_t(0x01020304u));
        WriteValue(output, VertexCount);
        WriteValue(output, Checksum());
        for (const auto& range : ranges)
        {
            WriteValue(output, range.first);
            WriteValue(output, range.count);
        }
        for (const auto& v : vertices)
        {
            WriteValue(output, v.u);
            WriteValue(output, v.v);
            WriteValue(output, v.edge);
        }
        return bool(output);
    }
}
