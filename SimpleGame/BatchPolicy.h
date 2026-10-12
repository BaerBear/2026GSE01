#pragma once
#include "MeshAsset.h"
#include <cstdint>

namespace prototype
{
    // Only adjacent commands merge. Different textures always remain ordering barriers.
    inline bool CanMergeDraws(bool unified,
                              PrimitiveMesh previous,
                              std::uint32_t previousTexture,
                              PrimitiveMesh next,
                              std::uint32_t nextTexture)
    {
        return previousTexture == nextTexture && (unified || previous == next);
    }
}
