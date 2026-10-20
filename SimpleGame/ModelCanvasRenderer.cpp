#include "ModelCanvasRenderer.h"
#include "WorldPosition.h"
#include <algorithm>
#include <cmath>
#include <cctype>

namespace prototype
{
    void DrawArtAppearance(SceneCanvas& canvas,
                           const ArtAppearance& appearance,
                           Vec2 feet,
                           float zoom,
                           float seconds,
                           bool moving)
    {
        struct Face
        {
            Vec2 points[3];
            Color color;
            float depth;
        };

        std::vector<Face> faces;
        const float scale = zoom * appearance.scale;
        auto encode = [](float linear)
        {
            linear = (std::max)(0.f, linear);
            return linear <= .0031308f ? linear * 12.92f
                                       : 1.055f * std::pow(linear, 1.f / 2.4f) - .055f;
        };
        for (const auto& part : appearance.parts)
        {
            const auto& asset = *part.model;
            int clip = -1;
            for (std::size_t i = 0; i < asset.clips.size(); ++i)
            {
                auto name = asset.clips[i].name;
                std::transform(name.begin(),
                               name.end(),
                               name.begin(),
                               [](unsigned char c)
                               {
                                   return char(std::tolower(c));
                               });
                if (name.find(moving ? "walk" : "idle") != std::string::npos)
                {
                    clip = int(i);
                    break;
                }
            }
            ModelPose sampled;
            if (clip >= 0)
                asset.Sample(clip, seconds, true, sampled);
            const auto& pose = clip >= 0 ? sampled : asset.bindPose;
            for (const auto& draw : asset.draws)
            {
                const auto& primitive = asset.primitives[draw.primitive];
                ModelMaterial material;
                if (primitive.material >= 0)
                    material = asset.materials[primitive.material];
                const auto replacement = appearance.replacements.find(material.name);
                if (replacement != appearance.replacements.end())
                    material = replacement->second;
                std::vector<ModelPoint> positions;
                positions.reserve(primitive.vertices.size());
                for (const auto& vertex : primitive.vertices)
                    positions.push_back(
                        ModelTransform(part.transform, asset.VertexPosition(draw, vertex, pose)));
                for (std::size_t i = 0; i < primitive.indices.size(); i += 3)
                {
                    Face face{};
                    ModelPoint p[3];
                    std::array<float, 4> vertexColor{};
                    for (int k = 0; k < 3; ++k)
                    {
                        const auto index = primitive.indices[i + k];
                        p[k] = positions[index];
                        // 2 meters per tile; glTF Y is elevation and -Z is map Y.
                        face.points[k] = {
                            feet.x + (p[k][0] + p[k][2]) * TileHalfWidth * .5f * scale,
                            feet.y + ((p[k][0] - p[k][2]) * TileHalfHeight * .5f - p[k][1] * 32) *
                                         scale};
                        face.depth += p[k][0] - p[k][2] + p[k][1] * .5f;
                        for (int c = 0; c < 4; ++c)
                            vertexColor[c] += primitive.vertices[index].color[c] / 3;
                    }
                    const ModelPoint a{{p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2]}};
                    const ModelPoint b{{p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2]}};
                    const ModelPoint normal{{a[1] * b[2] - a[2] * b[1],
                                             a[2] * b[0] - a[0] * b[2],
                                             a[0] * b[1] - a[1] * b[0]}};
                    const float length = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] +
                                                   normal[2] * normal[2]);
                    const float light =
                        .55f +
                        .45f * (std::max)(0.f,
                                          (normal[0] * .3f + normal[1] * .9f + normal[2] * .3f) /
                                              (std::max)(1e-8f, length));
                    face.color = {
                        encode(material.base[0] * vertexColor[0] * light + material.emission[0]),
                        encode(material.base[1] * vertexColor[1] * light + material.emission[1]),
                        encode(material.base[2] * vertexColor[2] * light + material.emission[2]),
                        material.base[3] * vertexColor[3]};
                    faces.push_back(face);
                }
            }
        }
        std::stable_sort(faces.begin(),
                         faces.end(),
                         [](const Face& a, const Face& b)
                         {
                             return a.depth < b.depth;
                         });
        for (const auto& face : faces)
            canvas.Triangle(face.points[0], face.points[1], face.points[2], face.color);
    }
}
