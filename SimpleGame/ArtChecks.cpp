#include "Prototype.h"
#include "ArtLibrary.h"
#include "ModelSkinning.h"
#include "ThirdParty/nlohmann/json.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>

namespace
{
    struct SkinFixture
    {
        std::filesystem::path path;

        SkinFixture()
        {
            wchar_t directory[MAX_PATH]{}, temporary[MAX_PATH]{};
            if (!GetTempPathW(MAX_PATH, directory) ||
                !GetTempFileNameW(directory, L"gsa", 0, temporary))
                throw std::runtime_error("cannot_create_art_test_fixture");
            path = temporary;
            auto glb = path;
            glb.replace_extension(L".glb");
            std::filesystem::rename(path, glb);
            path = glb;
        }

        ~SkinFixture()
        {
            std::error_code error;
            std::filesystem::remove(path, error);
        }

        void Write()
        {
            using Json = nlohmann::json;
            Json document = Json::parse(R"({"asset":{"version":"2.0"},"scene":0,
                "scenes":[{"nodes":[0,1]}],"nodes":[{"name":"RootJoint"},{"mesh":0,"skin":0}],
                "skins":[{"joints":[0],"skeleton":0}],"meshes":[{"primitives":[{"attributes":{}}]}],
                "bufferViews":[],"accessors":[],"animations":[]})");
            std::vector<unsigned char> binary;
            auto floats = [&](std::vector<float> values, const char* type, int count)
            {
                const int view = int(document["bufferViews"].size());
                document["bufferViews"].push_back({{"buffer", 0},
                                                   {"byteOffset", binary.size()},
                                                   {"byteLength", values.size() * sizeof(float)}});
                const auto offset = binary.size();
                binary.resize(offset + values.size() * sizeof(float));
                std::memcpy(binary.data() + offset, values.data(), values.size() * sizeof(float));
                const int accessor = int(document["accessors"].size());
                document["accessors"].push_back({{"bufferView", view},
                                                 {"componentType", 5126},
                                                 {"count", count},
                                                 {"type", type}});
                return accessor;
            };
            auto& attributes = document["meshes"][0]["primitives"][0]["attributes"];
            attributes["POSITION"] = floats({1, 0, 0, 0, 1, 0, 0, 0, 0}, "VEC3", 3);
            document["accessors"][0]["min"] = {0, 0, 0};
            document["accessors"][0]["max"] = {1, 1, 0};
            attributes["WEIGHTS_0"] = floats({1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}, "VEC4", 3);
            const int jointView = int(document["bufferViews"].size());
            document["bufferViews"].push_back(
                {{"buffer", 0}, {"byteOffset", binary.size()}, {"byteLength", 12}});
            binary.resize(binary.size() + 12, 0);
            attributes["JOINTS_0"] = document["accessors"].size();
            document["accessors"].push_back({{"bufferView", jointView},
                                             {"componentType", 5121},
                                             {"count", 3},
                                             {"type", "VEC4"}});
            document["skins"][0]["inverseBindMatrices"] =
                floats({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, "MAT4", 1);
            const int times = floats({0, 1}, "SCALAR", 2);
            const int linear = floats({0, 0, 0, 2, 0, 0}, "VEC3", 2);
            const int cubic =
                floats({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0}, "VEC3", 6);
            const int rotation = floats({0, 0, 0, 1, 0, 0, 1, 0}, "VEC4", 2);
            const char* interpolation[] = {"LINEAR", "STEP", "CUBICSPLINE", "LINEAR"};
            for (int i = 0; i < 4; ++i)
                document["animations"].push_back(
                    {{"name", "fixture_" + std::to_string(i)},
                     {"samplers",
                      Json::array({{{"input", times},
                                    {"output",
                                     i == 3   ? rotation
                                     : i == 2 ? cubic
                                              : linear},
                                    {"interpolation", interpolation[i]}}})},
                     {"channels",
                      Json::array(
                          {{{"sampler", 0},
                            {"target",
                             {{"node", 0}, {"path", i == 3 ? "rotation" : "translation"}}}}})}});
            document["buffers"] = Json::array({{{"byteLength", binary.size()}}});
            auto json = document.dump();
            while (json.size() % 4)
                json += ' ';
            while (binary.size() % 4)
                binary.push_back(0);
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            auto word = [&](std::uint32_t value)
            {
                out.write(reinterpret_cast<const char*>(&value), 4);
            };
            word(0x46546c67);
            word(2);
            word(std::uint32_t(28 + json.size() + binary.size()));
            word(std::uint32_t(json.size()));
            word(0x4e4f534a);
            out.write(json.data(), json.size());
            word(std::uint32_t(binary.size()));
            word(0x004e4942);
            out.write(reinterpret_cast<const char*>(binary.data()), binary.size());
            if (!out)
                throw std::runtime_error("fixture_write_failed");
        }
    };
}

int RunArtChecks()
{
    using namespace prototype;
    int failures = 0;
    auto check = [&](bool condition, const std::string& name)
    {
        std::cout << (condition ? "PASS: " : "FAIL: ") << name << '\n';
        if (!condition)
            ++failures;
    };
    try
    {
        const auto root = ArtLibrary::FindRoot();
        ArtLibrary library;
        std::string error;
        if (!library.Open(root, error))
        {
            check(false, error);
            return 1;
        }
        const bool stylized = std::filesystem::is_regular_file(
            library.Root() / "Erdia_Stylized_Characters_v3/Data/npc_part_catalog.json");
        std::size_t files = 0, actualSkins = 0, actualClips = 0;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(library.Root()))
            if (entry.path().extension() == ".glb" || entry.path().extension() == ".gltf")
            {
                const auto model = ModelAsset::Load(entry.path(), root, error);
                check(bool(model), entry.path().filename().u8string() + " " + error);
                if (model)
                {
                    ++files;
                    actualSkins += model->skinCount;
                    actualClips += model->clips.size();
                }
            }
        for (int i = 0; i < 210; ++i)
        {
            const auto resident = library.Resident(i);
            check(resident != nullptr, "resident appearance " + std::to_string(i));
            if (resident && i < 42)
            {
                SkinGeometry geometry;
                check(BuildSkinGeometry(*resident, geometry, error),
                      "common-rig GPU preparation " + std::to_string(i) + " " + error);
                check(geometry.driver && FindModelClip(*geometry.driver, "Idle") >= 0 &&
                          FindModelClip(*geometry.driver, "Walk") >= 0 &&
                          FindModelClip(*geometry.driver, "Run") >= 0,
                      "character uses one animated rig for idle, walk and run");
                if (stylized)
                {
                    check(geometry.baseColorImage && !geometry.baseColorImage->rgba.empty(),
                          "v3 appearance carries its embedded eye texture");
                    check(geometry.driver &&
                              FindModelClip(*geometry.driver, resident->attackClip) >= 0,
                          "v3 resident has a compatible attack clip");
                }
            }
        }
        check(library.Resident(42) == library.Resident(0) &&
                  library.Resident(-1, 42) == library.Resident(0),
              "expanded residents and successors share the fixed source appearance cache");
        if (stylized)
        {
            const auto rau = library.Resident(0);
            const auto maren = library.Resident(5);
            check(rau && rau->parts.size() == 1 &&
                      rau->parts[0].model == library.Mesh("__NPC_Preset_npc_rau") && maren &&
                      maren->parts.size() == 1 &&
                      maren->parts[0].model == library.Mesh("__NPC_Preset_npc_maren"),
                  "v3 story GLBs are selected for their linked roster identities");
            const auto bowPlayer = library.Player(false);
            const auto axePlayer = library.Player(true);
            SkinGeometry bowGeometry;
            check(bowPlayer && bowPlayer != axePlayer && bowPlayer == library.Player(false) &&
                      BuildSkinGeometry(*bowPlayer, bowGeometry, error) && bowGeometry.driver &&
                      FindModelClip(*bowGeometry.driver, "BowDrawRelease") >= 0 && axePlayer &&
                      axePlayer->attackClip == "SwordSlash",
                  "player equips cached bow or axe geometry with its own attack motion");
        }
        for (int species = 0; species < 7; ++species)
        {
            const auto creature = library.Creature(species);
            SkinGeometry geometry;
            check(creature && BuildSkinGeometry(*creature, geometry, error) && geometry.driver &&
                      geometry.driver->clips.size() == 12,
                  "v2 creature GPU preparation " + std::to_string(species) + " " + error);
        }
        if (std::filesystem::is_regular_file(library.Root() /
                                             "Erdia_Veil_Enemies_v1/Data/enemy_catalog.json"))
        {
            for (bool ranged : {false, true})
            {
                const std::string attack = ranged ? "EmberCast" : "RelicStrike";
                const auto appearance = library.VeilEnemy(ranged);
                SkinGeometry geometry;
                check(appearance && appearance == library.VeilEnemy(ranged) &&
                          appearance->attackClip == attack && appearance->attackImpact > 0 &&
                          BuildSkinGeometry(*appearance, geometry, error) && geometry.driver &&
                          FindModelClip(*geometry.driver, attack) >= 0,
                      "cached Veil enemy skin and attack: " + attack + " " + error);
            }
        }
        for (int town = 0; town < 7; ++town)
        {
            const auto house = library.Building(town);
            SkinGeometry geometry;
            check(house && BuildSkinGeometry(*house, geometry, error) && !geometry.driver &&
                      geometry.bindings.size() == 1,
                  "v1 town house combines to one static GPU mesh " + std::to_string(town));
        }
        const auto first = library.Mesh("SM_ER_NPC_Head_Male_01");
        check(first && first == library.Mesh("SM_ER_NPC_Head_Male_01"),
              "repeated load shares immutable geometry");
        check(!ModelAsset::Load(root / "../outside.glb", root, error),
              "outside-pack path rejected");
        std::cout << "Pack files=" << files << " actual skins=" << actualSkins
                  << " actual clips=" << actualClips << '\n';
        SkinFixture fixture;
        fixture.Write();
        const auto skinned = ModelAsset::Load(fixture.path, fixture.path.parent_path(), error);
        check(bool(skinned), "synthetic skinned GLB parses: " + error);
        if (skinned)
        {
            const auto& draw = skinned->draws.front();
            const auto& vertex = skinned->primitives[draw.primitive].vertices.front();
            ModelPose pose;
            ArtAppearance fixtureAppearance;
            fixtureAppearance.parts.push_back({skinned, ModelIdentity()});
            fixtureAppearance.skeleton = skinned;
            SkinGeometry fixtureGeometry;
            const bool prepared = BuildSkinGeometry(fixtureAppearance, fixtureGeometry, error);
            check(prepared, "synthetic GPU joint remapping: " + error);
            for (int clip = 0; clip < 3; ++clip)
            {
                skinned->Sample(clip, .5f, false, pose);
                const auto point = skinned->VertexPosition(draw, vertex, pose);
                check(std::abs(point[0] - (clip == 1 ? 1.f : 2.f)) < .001f,
                      "synthetic skin interpolation clip " + std::to_string(clip));
                if (prepared)
                {
                    std::vector<ModelMatrix> palette;
                    BuildSkinPalette(fixtureGeometry, pose, palette);
                    ModelPoint shaderReference{};
                    const auto& gpuVertex = fixtureGeometry.vertices.front();
                    for (int k = 0; k < 4; ++k)
                    {
                        const auto transformed =
                            ModelTransform(palette.at(gpuVertex.joints[k]), gpuVertex.position);
                        for (int axis = 0; axis < 3; ++axis)
                            shaderReference[axis] += transformed[axis] * gpuVertex.weights[k];
                    }
                    check(std::abs(shaderReference[0] - point[0]) < .001f &&
                              std::abs(shaderReference[1] - point[1]) < .001f,
                          "GPU palette equation matches CPU reference (not a GPU execution test)");
                }
            }
            skinned->Sample(3, .5f, false, pose);
            const auto rotated = skinned->VertexPosition(draw, vertex, pose);
            check(std::abs(rotated[0]) < .001f && std::abs(rotated[1] - 1) < .001f,
                  "quaternion shortest-path slerp");
            skinned->Sample(0, 1.5f, true, pose);
            check(std::abs(skinned->VertexPosition(draw, vertex, pose)[0] - 2) < .001f,
                  "animation time loops");
            ModelPose second;
            skinned->Sample(0, 0, false, second);
            check(std::abs(skinned->VertexPosition(draw, vertex, second)[0] - 1) < .001f &&
                      std::abs(skinned->VertexPosition(draw, vertex, pose)[0] - 2) < .001f,
                  "instances have independent poses while sharing one decoded mesh");
        }
    }
    catch (const std::exception& exception)
    {
        check(false, exception.what());
    }
    std::cout << "Failures: " << failures << '\n';
    return failures ? 1 : 0;
}
