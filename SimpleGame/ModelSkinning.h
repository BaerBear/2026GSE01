#pragma once
#include "ArtLibrary.h"

namespace prototype
{
    struct SkinVertex
    {
        ModelPoint position{};
        std::array<float, 4> color{{1, 1, 1, 1}};
        ModelPoint emission{};
        std::array<float, 4> weights{{1, 0, 0, 0}};
        std::array<std::uint16_t, 4> joints{};
    };

    struct SkinBinding
    {
        int node = -1;
        ModelMatrix inverseBind = ModelIdentity(), placement = ModelIdentity();
    };

    // CPU preparation happens once per appearance, never once per animation frame.
    struct SkinGeometry
    {
        std::vector<SkinVertex> vertices;
        std::vector<std::uint32_t> indices;
        std::vector<SkinBinding> bindings;
        std::shared_ptr<const ModelAsset> driver;
    };

    bool BuildSkinGeometry(const ArtAppearance& appearance,
                           SkinGeometry& output,
                           std::string& error);
    void BuildSkinPalette(const SkinGeometry& geometry,
                          const ModelPose& pose,
                          std::vector<ModelMatrix>& output);
    int FindModelClip(const ModelAsset& asset, const std::string& suffix);
}
