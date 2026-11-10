#define _CRT_SECURE_NO_WARNINGS
#include "ModelAsset.h"
#define CGLTF_IMPLEMENTATION
#include "ThirdParty/cgltf/cgltf.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <stdexcept>

#pragma comment(lib, "windowscodecs.lib")

namespace prototype
{
    namespace
    {
        constexpr std::size_t MaxFile = 64 * 1024 * 1024;
        constexpr std::size_t MaxVertices = 2000000;

        std::shared_ptr<const ModelImage> DecodeBaseColor(const cgltf_image& image)
        {
            const auto* view = image.buffer_view;
            if (!view || image.uri || !image.mime_type ||
                std::strcmp(image.mime_type, "image/png") || view->size == 0 ||
                view->size > 4 * 1024 * 1024)
                throw std::runtime_error("base_color_requires_embedded_png");
            const auto* bytes = cgltf_buffer_view_data(view);
            if (!bytes)
                throw std::runtime_error("missing_image_buffer");

            struct Apartment
            {
                HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

                ~Apartment()
                {
                    if (SUCCEEDED(result))
                        CoUninitialize();
                }
            } apartment;

            if (FAILED(apartment.result) && apartment.result != RPC_E_CHANGED_MODE)
                throw std::runtime_error("image_decoder_initialization_failed");

            using Microsoft::WRL::ComPtr;
            ComPtr<IWICImagingFactory> factory;
            ComPtr<IWICStream> stream;
            ComPtr<IWICBitmapDecoder> decoder;
            ComPtr<IWICBitmapFrameDecode> frame;
            ComPtr<IWICFormatConverter> converter;
            auto result = std::make_shared<ModelImage>();
            if (FAILED(CoCreateInstance(CLSID_WICImagingFactory,
                                        nullptr,
                                        CLSCTX_INPROC_SERVER,
                                        IID_PPV_ARGS(factory.GetAddressOf()))) ||
                FAILED(factory->CreateStream(stream.GetAddressOf())) ||
                FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes), DWORD(view->size))) ||
                FAILED(factory->CreateDecoderFromStream(stream.Get(),
                                                        nullptr,
                                                        WICDecodeMetadataCacheOnDemand,
                                                        decoder.GetAddressOf())) ||
                FAILED(decoder->GetFrame(0, frame.GetAddressOf())) ||
                FAILED(frame->GetSize(&result->width, &result->height)) || result->width == 0 ||
                result->height == 0 || result->width > 2048 || result->height > 2048 ||
                FAILED(factory->CreateFormatConverter(converter.GetAddressOf())) ||
                FAILED(converter->Initialize(frame.Get(),
                                             GUID_WICPixelFormat32bppRGBA,
                                             WICBitmapDitherTypeNone,
                                             nullptr,
                                             0,
                                             WICBitmapPaletteTypeCustom)))
                throw std::runtime_error("embedded_base_color_decode_failed");
            const unsigned stride = result->width * 4;
            result->rgba.resize(stride * result->height);
            if (FAILED(converter->CopyPixels(
                    nullptr, stride, UINT(result->rgba.size()), result->rgba.data())))
                throw std::runtime_error("embedded_base_color_pixels_failed");
            return result;
        }

        bool Inside(const std::filesystem::path& root, const std::filesystem::path& file)
        {
            auto r = root.begin(), f = file.begin();
            for (; r != root.end(); ++r, ++f)
                if (f == file.end() || *r != *f)
                    return false;
            return true;
        }

        std::vector<unsigned char> Bytes(const std::filesystem::path& path)
        {
            std::ifstream in(path, std::ios::binary | std::ios::ate);
            const auto size = in.tellg();
            if (!in || size <= 0 || size > std::streamoff(MaxFile))
                throw std::runtime_error("missing_or_oversized_asset");
            std::vector<unsigned char> result(static_cast<std::size_t>(size));
            in.seekg(0);
            if (!in.read(reinterpret_cast<char*>(result.data()), size))
                throw std::runtime_error("asset_read_failed");
            return result;
        }

        std::vector<float> Floats(const cgltf_accessor* accessor, int components)
        {
            if (!accessor || cgltf_num_components(accessor->type) != std::size_t(components) ||
                accessor->count > MaxVertices)
                throw std::runtime_error("invalid_or_oversized_accessor");
            std::vector<float> result(accessor->count * components);
            if (cgltf_accessor_unpack_floats(accessor, result.data(), result.size()) !=
                result.size())
                throw std::runtime_error("accessor_decode_failed");
            for (float value : result)
                if (!std::isfinite(value))
                    throw std::runtime_error("non_finite_accessor");
            return result;
        }

        const cgltf_accessor* Attribute(const cgltf_primitive& primitive, cgltf_attribute_type type)
        {
            for (std::size_t i = 0; i < primitive.attributes_count; ++i)
                if (primitive.attributes[i].type == type && primitive.attributes[i].index == 0)
                    return primitive.attributes[i].data;
            return nullptr;
        }

        std::array<float, 4> Key(const cgltf_animation_sampler& sampler,
                                 std::size_t index,
                                 int components)
        {
            std::array<float, 4> result{};
            if (!cgltf_accessor_read_float(sampler.output, index, result.data(), components))
                throw std::runtime_error("animation_key_read_failed");
            return result;
        }

        void NormalizeQuaternion(std::array<float, 4>& q)
        {
            float length = 0;
            for (float v : q)
                length += v * v;
            if (length < 1e-12f)
                q = {{0, 0, 0, 1}};
            else
                for (float& v : q)
                    v /= std::sqrt(length);
        }

        std::array<float, 4> SampleChannel(const cgltf_animation_channel& channel, float time)
        {
            const auto& sampler = *channel.sampler;
            const int components =
                channel.target_path == cgltf_animation_path_type_rotation ? 4 : 3;
            std::size_t a = 0, b = sampler.input->count - 1;
            while (a < b)
            {
                const auto mid = (a + b + 1) / 2;
                float key = 0;
                cgltf_accessor_read_float(sampler.input, mid, &key, 1);
                if (key <= time)
                    a = mid;
                else
                    b = mid - 1;
            }
            b = (std::min)(a + 1, sampler.input->count - 1);
            float ta = 0, tb = 0;
            cgltf_accessor_read_float(sampler.input, a, &ta, 1);
            cgltf_accessor_read_float(sampler.input, b, &tb, 1);
            const float t = tb > ta ? (std::clamp)((time - ta) / (tb - ta), 0.f, 1.f) : 0;
            const bool cubic = sampler.interpolation == cgltf_interpolation_type_cubic_spline;
            auto qa = Key(sampler, cubic ? a * 3 + 1 : a, components);
            const auto qb = Key(sampler, cubic ? b * 3 + 1 : b, components);
            if (a == b || sampler.interpolation == cgltf_interpolation_type_step)
                return qa;
            if (cubic)
            {
                const auto out = Key(sampler, a * 3 + 2, components),
                           in = Key(sampler, b * 3, components);
                const float t2 = t * t, t3 = t2 * t;
                for (int i = 0; i < components; ++i)
                    qa[i] = (2 * t3 - 3 * t2 + 1) * qa[i] + (t3 - 2 * t2 + t) * (tb - ta) * out[i] +
                            (-2 * t3 + 3 * t2) * qb[i] + (t3 - t2) * (tb - ta) * in[i];
            }
            else if (components == 4)
            {
                auto target = qb;
                float dot = 0;
                for (int i = 0; i < 4; ++i)
                    dot += qa[i] * target[i];
                if (dot < 0)
                {
                    for (float& v : target)
                        v = -v;
                    dot = -dot;
                }
                const float angle = std::acos((std::clamp)(dot, -1.f, 1.f));
                const float wa = dot > .9995f ? 1 - t : std::sin((1 - t) * angle) / std::sin(angle);
                const float wb = dot > .9995f ? t : std::sin(t * angle) / std::sin(angle);
                for (int i = 0; i < 4; ++i)
                    qa[i] = qa[i] * wa + target[i] * wb;
            }
            else
                for (int i = 0; i < components; ++i)
                    qa[i] += (qb[i] - qa[i]) * t;
            if (components == 4)
                NormalizeQuaternion(qa);
            return qa;
        }
    }

    ModelMatrix ModelIdentity()
    {
        return {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    }

    ModelMatrix ModelMultiply(const ModelMatrix& a, const ModelMatrix& b)
    {
        ModelMatrix result{};
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                for (int k = 0; k < 4; ++k)
                    result[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
        return result;
    }

    ModelPoint ModelTransform(const ModelMatrix& m, const ModelPoint& p)
    {
        return {{m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12],
                 m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
                 m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]}};
    }

    struct ModelAsset::Source
    {
        std::vector<unsigned char> file;
        std::vector<std::vector<unsigned char>> buffers;
        cgltf_data* data = nullptr;

        ~Source()
        {
            if (data)
                cgltf_free(data);
        }
    };

    std::shared_ptr<ModelAsset> ModelAsset::Load(const std::filesystem::path& file,
                                                 const std::filesystem::path& allowedRoot,
                                                 std::string& error)
    {
        try
        {
            const auto root = std::filesystem::weakly_canonical(allowedRoot);
            const auto path = std::filesystem::weakly_canonical(file);
            if (!Inside(root, path) || (path.extension() != ".glb" && path.extension() != ".gltf"))
                throw std::runtime_error("asset_path_outside_root_or_unsupported_format");
            auto asset = std::make_shared<ModelAsset>();
            asset->source = std::make_shared<Source>();
            auto& storage = *asset->source;
            storage.file = Bytes(path);
            cgltf_options options{};
            if (cgltf_parse(&options, storage.file.data(), storage.file.size(), &storage.data) !=
                cgltf_result_success)
                throw std::runtime_error("gltf_parse_failed");
            auto& data = *storage.data;
            if (data.nodes_count > 4096 || data.skins_count > 128 || data.meshes_count > 4096 ||
                data.animations_count > 256 || data.buffers_count > 256 ||
                data.materials_count > 4096)
                throw std::runtime_error("model_structure_limit");
            for (std::size_t i = 0; i < data.extensions_required_count; ++i)
            {
                const std::string extension(data.extensions_required[i]);
                if (extension != "KHR_materials_unlit" &&
                    extension != "KHR_materials_emissive_strength")
                    throw std::runtime_error("unsupported_required_extension:" + extension);
            }
            storage.buffers.resize(data.buffers_count);
            std::size_t totalBytes = storage.file.size();
            for (std::size_t i = 0; i < data.buffers_count; ++i)
            {
                auto& buffer = data.buffers[i];
                if (buffer.uri)
                {
                    const std::string uri(buffer.uri);
                    if (uri.find(':') != std::string::npos || uri.find('%') != std::string::npos)
                        throw std::runtime_error("external_buffer_requires_plain_relative_uri");
                    const auto bufferPath = std::filesystem::weakly_canonical(
                        path.parent_path() / std::filesystem::u8path(uri));
                    if (!Inside(root, bufferPath))
                        throw std::runtime_error("external_buffer_outside_pack");
                    storage.buffers[i] = Bytes(bufferPath);
                    totalBytes += storage.buffers[i].size();
                    if (totalBytes > MaxFile || storage.buffers[i].size() < buffer.size)
                        throw std::runtime_error("external_buffer_size_limit");
                    buffer.data = storage.buffers[i].data();
                }
                else if (i == 0 && data.bin && buffer.size <= data.bin_size)
                    buffer.data = const_cast<void*>(data.bin);
                else
                    throw std::runtime_error("missing_binary_buffer");
                buffer.data_free_method = cgltf_data_free_method_none;
            }
            if (cgltf_validate(&data) != cgltf_result_success)
                throw std::runtime_error("gltf_validation_failed");
            std::map<const cgltf_image*, std::shared_ptr<const ModelImage>> images;
            for (std::size_t i = 0; i < data.materials_count; ++i)
            {
                const auto& material = data.materials[i];
                if (material.normal_texture.texture || material.emissive_texture.texture ||
                    material.occlusion_texture.texture ||
                    material.pbr_metallic_roughness.metallic_roughness_texture.texture)
                    throw std::runtime_error("only_base_color_texture_supported");
                ModelMaterial m;
                if (material.name)
                    m.name = material.name;
                if (material.has_pbr_metallic_roughness)
                    std::copy_n(
                        material.pbr_metallic_roughness.base_color_factor, 4, m.base.begin());
                const auto& color = material.pbr_metallic_roughness.base_color_texture;
                if (color.texture)
                {
                    const auto* image = color.texture->image;
                    if (!image || color.texcoord != 0 || color.has_transform)
                        throw std::runtime_error("unsupported_base_color_binding");
                    auto& decoded = images[image];
                    if (!decoded)
                        decoded = DecodeBaseColor(*image);
                    m.baseColorImage = decoded;
                }
                const float strength = material.has_emissive_strength
                                           ? material.emissive_strength.emissive_strength
                                           : 1;
                for (int k = 0; k < 3; ++k)
                    m.emission[k] = material.emissive_factor[k] * strength;
                m.doubleSided = material.double_sided != 0;
                asset->materials.push_back(m);
            }
            std::vector<std::vector<int>> meshes(data.meshes_count);
            std::size_t vertexTotal = 0, indexTotal = 0;
            // Appearance rendering uses neutral geometry for optional morph channels (bowstring).
            for (std::size_t i = 0; i < data.nodes_count; ++i)
                for (std::size_t w = 0; w < data.nodes[i].weights_count; ++w)
                    if (data.nodes[i].weights[w] != 0)
                        throw std::runtime_error("non_neutral_morph_default");
            for (std::size_t i = 0; i < data.meshes_count; ++i)
            {
                for (std::size_t w = 0; w < data.meshes[i].weights_count; ++w)
                    if (data.meshes[i].weights[w] != 0)
                        throw std::runtime_error("non_neutral_morph_default");
                for (std::size_t j = 0; j < data.meshes[i].primitives_count; ++j)
                {
                    const auto& p = data.meshes[i].primitives[j];
                    if (p.type != cgltf_primitive_type_triangles || p.has_draco_mesh_compression)
                        throw std::runtime_error("only_uncompressed_triangles_supported");
                    if (p.material &&
                        asset->materials.at(p.material - data.materials).baseColorImage &&
                        !Attribute(p, cgltf_attribute_type_texcoord))
                        throw std::runtime_error("base_color_requires_texcoord_0");
                    const auto positions = Floats(Attribute(p, cgltf_attribute_type_position), 3);
                    const auto count = positions.size() / 3;
                    vertexTotal += count;
                    if (!count || vertexTotal > MaxVertices || asset->primitives.size() >= 8192)
                        throw std::runtime_error("model_vertex_or_primitive_limit");
                    ModelPrimitive result;
                    result.vertices.resize(count);
                    for (std::size_t v = 0; v < count; ++v)
                        std::copy_n(
                            positions.data() + v * 3, 3, result.vertices[v].position.begin());
                    for (auto type : {cgltf_attribute_type_normal,
                                      cgltf_attribute_type_texcoord,
                                      cgltf_attribute_type_color,
                                      cgltf_attribute_type_joints,
                                      cgltf_attribute_type_weights})
                    {
                        const auto accessor = Attribute(p, type);
                        if (!accessor)
                            continue;
                        const int components = int(cgltf_num_components(accessor->type));
                        if (accessor->count != count ||
                            (type == cgltf_attribute_type_texcoord ? components != 2
                             : type == cgltf_attribute_type_normal ? components != 3
                             : type == cgltf_attribute_type_color
                                 ? (components != 3 && components != 4)
                                 : components != 4))
                            throw std::runtime_error("attribute_shape_mismatch");
                        const auto values = Floats(accessor, components);
                        for (std::size_t v = 0; v < count; ++v)
                            for (int k = 0; k < components; ++k)
                            {
                                const float value = values[v * components + k];
                                auto& vertex = result.vertices[v];
                                if (type == cgltf_attribute_type_normal)
                                    vertex.normal[k] = value;
                                if (type == cgltf_attribute_type_texcoord)
                                    vertex.uv[k] = value;
                                if (type == cgltf_attribute_type_color)
                                    vertex.color[k] = value;
                                if (type == cgltf_attribute_type_weights)
                                {
                                    if (value < 0)
                                        throw std::runtime_error("negative_skin_weight");
                                    vertex.weights[k] = value;
                                }
                                if (type == cgltf_attribute_type_joints)
                                {
                                    if (value < 0 || value > 255 || std::floor(value) != value)
                                        throw std::runtime_error("skin_joint_limit");
                                    vertex.joints[k] = std::uint16_t(value);
                                }
                            }
                    }
                    const bool joints = Attribute(p, cgltf_attribute_type_joints) != nullptr;
                    const bool weights = Attribute(p, cgltf_attribute_type_weights) != nullptr;
                    if (joints != weights)
                        throw std::runtime_error("incomplete_skin_attributes");
                    result.weighted = joints;
                    for (std::size_t a = 0; a < p.attributes_count; ++a)
                        if (p.attributes[a].index > 0 &&
                            (p.attributes[a].type == cgltf_attribute_type_joints ||
                             p.attributes[a].type == cgltf_attribute_type_weights))
                            throw std::runtime_error("more_than_four_skin_influences");
                    for (auto& vertex : result.vertices)
                    {
                        float sum = 0;
                        for (float weight : vertex.weights)
                            sum += weight;
                        if (joints && sum < 1e-8f)
                            throw std::runtime_error("zero_skin_weights");
                        if (joints)
                            for (float& weight : vertex.weights)
                                weight /= sum;
                    }
                    const auto indices = p.indices ? p.indices->count : count;
                    indexTotal += indices;
                    if (indexTotal > MaxVertices * 6 || indices % 3 ||
                        (p.indices && p.indices->is_sparse))
                        throw std::runtime_error("invalid_or_sparse_index_buffer");
                    for (std::size_t index = 0; index < indices; ++index)
                    {
                        const auto value =
                            p.indices ? cgltf_accessor_read_index(p.indices, index) : index;
                        if (value >= count)
                            throw std::runtime_error("index_out_of_range");
                        result.indices.push_back(std::uint32_t(value));
                    }
                    result.material = p.material ? int(p.material - data.materials) : -1;
                    meshes[i].push_back(int(asset->primitives.size()));
                    asset->primitives.push_back(std::move(result));
                }
            }
            std::vector<bool> active(data.nodes_count, false);
            std::function<void(cgltf_node*)> visit = [&](cgltf_node* node)
            {
                if (!node)
                    throw std::runtime_error("null_scene_node");
                const auto index = std::size_t(node - data.nodes);
                if (active[index])
                    throw std::runtime_error("scene_cycle_or_duplicate_node");
                active[index] = true;
                for (std::size_t i = 0; i < node->children_count; ++i)
                    visit(node->children[i]);
            };
            if (data.scene)
                for (std::size_t i = 0; i < data.scene->nodes_count; ++i)
                    visit(data.scene->nodes[i]);
            else
                for (std::size_t i = 0; i < data.nodes_count; ++i)
                    if (!data.nodes[i].parent)
                        visit(data.nodes + i);
            for (std::size_t i = 0; i < data.nodes_count; ++i)
            {
                const auto& node = data.nodes[i];
                asset->nodeNames.push_back(node.name ? node.name : "");
                std::size_t depth = 0;
                for (auto parent = node.parent; parent; parent = parent->parent)
                    if (++depth > data.nodes_count)
                        throw std::runtime_error("node_parent_cycle");
                if (node.has_mesh_gpu_instancing)
                    throw std::runtime_error("gltf_node_instancing_extension_not_supported");
                if (active[i] && node.mesh)
                    for (int primitive : meshes[node.mesh - data.meshes])
                        asset->draws.push_back(
                            {int(i), primitive, node.skin ? int(node.skin - data.skins) : -1});
            }
            for (std::size_t i = 0; i < data.skins_count; ++i)
            {
                const auto& skin = data.skins[i];
                ModelSkin decoded;
                if (!skin.joints_count || skin.joints_count > 256)
                    throw std::runtime_error("skin_joint_limit");
                if (skin.inverse_bind_matrices &&
                    (skin.inverse_bind_matrices->is_sparse ||
                     skin.inverse_bind_matrices->count != skin.joints_count ||
                     cgltf_num_components(skin.inverse_bind_matrices->type) != 16))
                    throw std::runtime_error("inverse_bind_shape_mismatch");
                if (skin.inverse_bind_matrices)
                    Floats(skin.inverse_bind_matrices, 16);
                for (std::size_t j = 0; j < skin.joints_count; ++j)
                {
                    if (!skin.joints[j])
                        throw std::runtime_error("null_skin_joint");
                    decoded.nodes.push_back(int(skin.joints[j] - data.nodes));
                    auto inverse = ModelIdentity();
                    if (skin.inverse_bind_matrices)
                        cgltf_accessor_read_float(
                            skin.inverse_bind_matrices, j, inverse.data(), 16);
                    decoded.inverseBind.push_back(inverse);
                }
                asset->skins.push_back(std::move(decoded));
            }
            for (const auto& draw : asset->draws)
                if (draw.skin >= 0)
                {
                    if (!asset->primitives[draw.primitive].weighted)
                        throw std::runtime_error("skinned_mesh_missing_weights");
                    for (const auto& vertex : asset->primitives[draw.primitive].vertices)
                        for (int k = 0; k < 4; ++k)
                            if (vertex.weights[k] > 0 &&
                                vertex.joints[k] >= data.skins[draw.skin].joints_count)
                                throw std::runtime_error("vertex_joint_out_of_range");
                }
            for (std::size_t i = 0; i < data.animations_count; ++i)
            {
                const auto& animation = data.animations[i];
                ModelClip clip{animation.name ? animation.name : "clip_" + std::to_string(i), 0};
                for (std::size_t j = 0; j < animation.channels_count; ++j)
                {
                    const auto& channel = animation.channels[j];
                    if (channel.target_path == cgltf_animation_path_type_weights)
                        continue; // Morph animation does not affect the neutral runtime appearance.
                    if (!channel.target_node || !channel.sampler || !channel.sampler->input ||
                        !channel.sampler->output || channel.target_node->has_matrix ||
                        (channel.target_path != cgltf_animation_path_type_translation &&
                         channel.target_path != cgltf_animation_path_type_rotation &&
                         channel.target_path != cgltf_animation_path_type_scale))
                        throw std::runtime_error("unsupported_animation_target");
                    const auto times = Floats(channel.sampler->input, 1);
                    const int components =
                        channel.target_path == cgltf_animation_path_type_rotation ? 4 : 3;
                    const auto values = Floats(channel.sampler->output, components);
                    if (times.empty() || times.front() < 0 ||
                        !std::is_sorted(times.begin(), times.end()) ||
                        std::adjacent_find(times.begin(), times.end()) != times.end() ||
                        channel.sampler->input->is_sparse || channel.sampler->output->is_sparse ||
                        values.size() != times.size() * components *
                                             (channel.sampler->interpolation ==
                                                      cgltf_interpolation_type_cubic_spline
                                                  ? 3
                                                  : 1))
                        throw std::runtime_error("invalid_animation_sampler");
                    clip.duration = (std::max)(clip.duration, times.back());
                }
                asset->clips.push_back(clip);
            }
            asset->nodeCount = data.nodes_count;
            asset->skinCount = data.skins_count;
            asset->Sample(-1, 0, false, asset->bindPose);
            for (const auto& matrix : asset->bindPose.nodes)
                for (float value : matrix)
                    if (!std::isfinite(value))
                        throw std::runtime_error("non_finite_node_transform");
            if (asset->draws.empty())
                throw std::runtime_error("selected_scene_has_no_mesh");
            error.clear();
            return asset;
        }
        catch (const std::exception& exception)
        {
            error = exception.what();
            return {};
        }
    }

    void ModelAsset::Sample(int clip, float seconds, bool loop, ModelPose& output) const
    {
        if (!source)
        {
            output = {};
            return;
        }
        auto& data = *source->data;
        std::vector<cgltf_node> nodes(data.nodes, data.nodes + data.nodes_count);
        if (clip >= 0 && clip < int(clips.size()) && std::isfinite(seconds))
        {
            const float duration = clips[clip].duration;
            const float time = loop && duration > 0 ? std::fmod((std::max)(0.f, seconds), duration)
                                                    : (std::clamp)(seconds, 0.f, duration);
            const auto& animation = data.animations[clip];
            for (std::size_t i = 0; i < animation.channels_count; ++i)
            {
                const auto& channel = animation.channels[i];
                if (channel.target_path == cgltf_animation_path_type_weights)
                    continue;
                auto& node = nodes[channel.target_node - data.nodes];
                const auto value = SampleChannel(channel, time);
                if (channel.target_path == cgltf_animation_path_type_translation)
                {
                    std::copy_n(value.begin(), 3, node.translation);
                    node.has_translation = true;
                }
                if (channel.target_path == cgltf_animation_path_type_rotation)
                {
                    std::copy_n(value.begin(), 4, node.rotation);
                    node.has_rotation = true;
                }
                if (channel.target_path == cgltf_animation_path_type_scale)
                {
                    std::copy_n(value.begin(), 3, node.scale);
                    node.has_scale = true;
                }
            }
        }
        for (std::size_t i = 0; i < nodes.size(); ++i)
            nodes[i].parent =
                data.nodes[i].parent ? &nodes[data.nodes[i].parent - data.nodes] : nullptr;
        output.nodes.resize(nodes.size());
        for (std::size_t i = 0; i < nodes.size(); ++i)
            cgltf_node_transform_world(&nodes[i], output.nodes[i].data());
        output.joints.resize(data.skins_count);
        for (std::size_t i = 0; i < data.skins_count; ++i)
        {
            const auto& skin = data.skins[i];
            output.joints[i].resize(skin.joints_count);
            for (std::size_t j = 0; j < skin.joints_count; ++j)
            {
                auto inverse = ModelIdentity();
                if (skin.inverse_bind_matrices)
                    cgltf_accessor_read_float(skin.inverse_bind_matrices, j, inverse.data(), 16);
                output.joints[i][j] =
                    ModelMultiply(output.nodes[skin.joints[j] - data.nodes], inverse);
            }
        }
    }

    ModelPoint ModelAsset::VertexPosition(const ModelDraw& draw,
                                          const ModelVertex& vertex,
                                          const ModelPose& pose) const
    {
        if (draw.skin < 0)
            return ModelTransform(pose.nodes[draw.node], vertex.position);
        ModelPoint point{};
        for (int i = 0; i < 4; ++i)
            if (vertex.weights[i] > 0)
            {
                const auto part =
                    ModelTransform(pose.joints[draw.skin][vertex.joints[i]], vertex.position);
                for (int k = 0; k < 3; ++k)
                    point[k] += part[k] * vertex.weights[i];
            }
        return point;
    }
}
