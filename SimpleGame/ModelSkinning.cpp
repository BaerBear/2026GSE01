#include "ModelSkinning.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <tuple>

namespace prototype
{
    int FindModelClip(const ModelAsset& asset, const std::string& suffix)
    {
        for (std::size_t i = 0; i < asset.clips.size(); ++i)
        {
            const auto& name = asset.clips[i].name;
            if (name == suffix ||
                (name.size() > suffix.size() &&
                 name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0 &&
                 name[name.size() - suffix.size() - 1] == '_'))
                return int(i);
        }
        return -1;
    }

    bool BuildSkinGeometry(const ArtAppearance& appearance,
                           SkinGeometry& output,
                           std::string& error)
    {
        try
        {
            SkinGeometry staged;
            staged.driver = appearance.skeleton;
            for (const auto& part : appearance.parts)
                if (!staged.driver && part.model && !part.model->skins.empty())
                    staged.driver = part.model;
            std::map<std::string, int> bones;
            if (staged.driver)
                for (const auto& skin : staged.driver->skins)
                    for (int node : skin.nodes)
                    {
                        const auto& name = staged.driver->nodeNames.at(node);
                        const auto inserted = bones.emplace(name, node);
                        if (name.empty() || (!inserted.second && inserted.first->second != node))
                            throw std::runtime_error("ambiguous_common_bone_name");
                    }

            // Palette slot zero is identity for static baked geometry.
            staged.bindings.push_back({});
            std::map<std::tuple<int, ModelMatrix, ModelMatrix>, std::uint16_t> slots;
            for (const auto& part : appearance.parts)
            {
                if (!part.model)
                    throw std::runtime_error("missing_appearance_part");
                const auto& asset = *part.model;
                for (const auto& draw : asset.draws)
                {
                    const auto& primitive = asset.primitives.at(draw.primitive);
                    std::vector<std::uint16_t> remap;
                    if (draw.skin >= 0)
                    {
                        const auto& skin = asset.skins.at(draw.skin);
                        for (std::size_t joint = 0; joint < skin.nodes.size(); ++joint)
                        {
                            const int node = skin.nodes[joint];
                            const auto mapped = bones.find(asset.nodeNames.at(node));
                            if (mapped == bones.end())
                                throw std::runtime_error("modular_bone_missing_from_common_rig");
                            const auto& expected = staged.driver->bindPose.nodes.at(mapped->second);
                            const auto& actual = asset.bindPose.nodes.at(node);
                            for (int k = 0; k < 16; ++k)
                                if (std::abs(actual[k] - expected[k]) > .002f)
                                    throw std::runtime_error("modular_bind_pose_mismatch");
                            const auto key = std::make_tuple(
                                mapped->second, skin.inverseBind[joint], part.transform);
                            auto found = slots.find(key);
                            if (found == slots.end())
                            {
                                if (staged.bindings.size() >= 4096)
                                    throw std::runtime_error("combined_palette_limit");
                                const auto slot = std::uint16_t(staged.bindings.size());
                                staged.bindings.push_back(
                                    {mapped->second, skin.inverseBind[joint], part.transform});
                                found = slots.emplace(key, slot).first;
                            }
                            remap.push_back(found->second);
                        }
                    }
                    ModelMaterial material;
                    if (primitive.material >= 0)
                        material = asset.materials.at(primitive.material);
                    const auto replacement = appearance.replacements.find(material.name);
                    if (replacement != appearance.replacements.end())
                        material.base = replacement->second.base;
                    if (material.baseColorImage)
                    {
                        if (staged.baseColorImage &&
                            staged.baseColorImage != material.baseColorImage)
                            throw std::runtime_error(
                                "combined_appearance_has_multiple_base_color_images");
                        staged.baseColorImage = material.baseColorImage;
                    }
                    if (staged.vertices.size() + primitive.vertices.size() > 4000000 ||
                        staged.indices.size() + primitive.indices.size() > 12000000)
                        throw std::runtime_error("combined_geometry_limit");
                    const auto first = std::uint32_t(staged.vertices.size());
                    for (const auto& vertex : primitive.vertices)
                    {
                        SkinVertex result;
                        result.position =
                            draw.skin >= 0
                                ? vertex.position
                                : ModelTransform(ModelMultiply(part.transform,
                                                               asset.bindPose.nodes.at(draw.node)),
                                                 vertex.position);
                        for (int k = 0; k < 4; ++k)
                            result.color[k] = material.base[k] * vertex.color[k];
                        result.emission = material.emission;
                        if (material.baseColorImage)
                            result.textureUv = {{vertex.uv[0], vertex.uv[1], 1}};
                        if (draw.skin >= 0)
                        {
                            result.weights = vertex.weights;
                            for (int k = 0; k < 4; ++k)
                                result.joints[k] =
                                    result.weights[k] > 0 ? remap.at(vertex.joints[k]) : 0;
                        }
                        staged.vertices.push_back(result);
                    }
                    for (auto index : primitive.indices)
                        staged.indices.push_back(first + index);
                }
            }
            if (staged.indices.empty())
                throw std::runtime_error("empty_combined_geometry");
            output = std::move(staged);
            error.clear();
            return true;
        }
        catch (const std::exception& exception)
        {
            output = {};
            error = exception.what();
            return false;
        }
    }

    void BuildSkinPalette(const SkinGeometry& geometry,
                          const ModelPose& pose,
                          std::vector<ModelMatrix>& output)
    {
        output.resize(geometry.bindings.size());
        for (std::size_t i = 0; i < geometry.bindings.size(); ++i)
        {
            const auto& binding = geometry.bindings[i];
            output[i] = binding.node < 0 ? ModelIdentity()
                                         : ModelMultiply(binding.placement,
                                                         ModelMultiply(pose.nodes.at(binding.node),
                                                                       binding.inverseBind));
        }
    }
}
