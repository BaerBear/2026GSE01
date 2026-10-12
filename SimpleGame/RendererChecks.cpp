#include "Prototype.h"
#include "MeshAsset.h"
#include "BatchPolicy.h"
#include <iostream>
#include <limits>
#include <sstream>
#include <vector>

int RunRendererChecks()
{
    using namespace prototype;
    int failures = 0;
    auto check = [&](bool value, const char* message)
    {
        std::cout << (value ? "PASS: " : "FAIL: ") << message << '\n';
        if (!value)
            ++failures;
    };
    const auto generated = MeshAsset::Generate();
    check(generated.Valid() && generated.vertices.size() == 465,
          "primitive asset layout is bounded and valid");
    std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);
    check(generated.Write(stream), "mesh asset serializes");
    MeshAsset loaded;
    std::string reason;
    check(loaded.Read(stream, reason) && loaded.Checksum() == generated.Checksum(),
          "binary asset round trip preserves geometry");
    auto corrupt = stream.str();
    corrupt.back() ^= 1;
    std::istringstream bad(corrupt, std::ios::binary);
    const auto previous = loaded.Checksum();
    check(!loaded.Read(bad, reason) && loaded.Checksum() == previous,
          "checksum failure preserves existing asset");
    std::istringstream truncated(stream.str().substr(0, 50), std::ios::binary);
    check(!loaded.Read(truncated, reason), "truncated asset rejected");
    std::istringstream trailing(stream.str() + "x", std::ios::binary);
    check(!loaded.Read(trailing, reason), "unexpected trailing data rejected");
    auto invalid = generated;
    invalid.vertices[0].u = (std::numeric_limits<float>::quiet_NaN)();
    check(!invalid.Valid(), "non-finite vertex rejected");
    invalid = generated;
    invalid.ranges[0].count = 999999;
    check(!invalid.Valid(), "invalid mesh range rejected before upload");

    struct Command
    {
        PrimitiveMesh mesh;
        std::uint32_t texture;
    };

    const std::vector<Command> commands = {{PrimitiveMesh::Quad, 1},
                                           {PrimitiveMesh::Disc, 1},
                                           {PrimitiveMesh::Triangle, 1},
                                           {PrimitiveMesh::Ring, 1},
                                           {PrimitiveMesh::Quad, 2},
                                           {PrimitiveMesh::Quad, 1},
                                           {PrimitiveMesh::Quad, 2}};
    auto count = [&](bool unified)
    {
        unsigned batches = 1;
        for (std::size_t i = 1; i < commands.size(); ++i)
            if (!CanMergeDraws(unified,
                               commands[i - 1].mesh,
                               commands[i - 1].texture,
                               commands[i].mesh,
                               commands[i].texture))
                ++batches;
        return batches;
    };
    check(count(false) == 7 && count(true) == 4,
          "mixed shapes merge without moving texture barriers");
    check(!CanMergeDraws(true, PrimitiveMesh::Quad, 1, PrimitiveMesh::Quad, 2),
          "different textures never merge");
    check(CanMergeDraws(false, PrimitiveMesh::Quad, 1, PrimitiveMesh::Quad, 1),
          "legacy adjacent batching preserved");
    std::cout << "Failures: " << failures << '\n';
    return failures ? 1 : 0;
}
