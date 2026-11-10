#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace prototype
{
    using ModelMatrix = std::array<float, 16>; // Column-major glTF coordinates, meters, Y up.
    using ModelPoint = std::array<float, 3>;
    ModelMatrix ModelIdentity();
    ModelMatrix ModelMultiply(const ModelMatrix& a, const ModelMatrix& b);
    ModelPoint ModelTransform(const ModelMatrix& matrix, const ModelPoint& point);

    struct ModelVertex
    {
        ModelPoint position{}, normal{};
        std::array<float, 2> uv{};
        std::array<float, 4> color{{1, 1, 1, 1}}, weights{};
        std::array<std::uint16_t, 4> joints{};
    };

    struct ModelImage
    {
        unsigned width = 0, height = 0;
        std::vector<std::uint8_t> rgba;
    };

    struct ModelMaterial
    {
        std::string name;
        std::array<float, 4> base{{1, 1, 1, 1}};
        ModelPoint emission{};
        std::shared_ptr<const ModelImage> baseColorImage;
        bool doubleSided = false;
    };

    struct ModelPrimitive
    {
        std::vector<ModelVertex> vertices;
        std::vector<std::uint32_t> indices;
        int material = -1;
        bool weighted = false;
    };

    struct ModelDraw
    {
        int node = -1, primitive = -1, skin = -1;
    };

    struct ModelSkin
    {
        std::vector<int> nodes;
        std::vector<ModelMatrix> inverseBind;
    };

    struct ModelPose
    {
        std::vector<ModelMatrix> nodes;
        std::vector<std::vector<ModelMatrix>> joints; // World joint * inverse bind per skin.
    };

    struct ModelClip
    {
        std::string name;
        float duration = 0;
    };

    // Immutable decoded geometry is shared; every consumer owns its own sampled pose.
    class ModelAsset
    {
    public:
        std::vector<ModelPrimitive> primitives;
        std::vector<ModelMaterial> materials;
        std::vector<ModelDraw> draws;
        std::vector<ModelClip> clips;
        std::vector<ModelSkin> skins;
        std::vector<std::string> nodeNames; // Bone/socket lookup, same indices as ModelPose::nodes.
        std::size_t nodeCount = 0, skinCount = 0;
        ModelPose bindPose;
        static std::shared_ptr<ModelAsset> Load(const std::filesystem::path& file,
                                                const std::filesystem::path& allowedRoot,
                                                std::string& error);
        void Sample(int clip, float seconds, bool loop, ModelPose& output) const;
        ModelPoint VertexPosition(const ModelDraw& draw,
                                  const ModelVertex& vertex,
                                  const ModelPose& pose) const;

    private:
        struct Source;
        std::shared_ptr<Source> source;
    };
}
