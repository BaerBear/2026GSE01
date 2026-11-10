#include "ArtLibrary.h"
#include "PerformanceLog.h"
#include "FrameProfiler.h"
#include "ModelSkinning.h"
#include "ThirdParty/nlohmann/json.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <set>
#include <stdexcept>

namespace prototype
{
    using Json = nlohmann::json;

    namespace
    {
        struct VeilArt
        {
            const char* name;
            const char* attack;
            float impactTime;
        };

        // The contact and release poses in the exported 24 fps clips.
        constexpr VeilArt VeilModels[] = {{"AshAcolyte", "RelicStrike", 12.f / 24},
                                          {"EmberMage", "EmberCast", 22.f / 24}};

        Json ReadJson(const std::filesystem::path& file)
        {
            if (!std::filesystem::is_regular_file(file) ||
                std::filesystem::file_size(file) > 8 * 1024 * 1024)
                throw std::runtime_error("missing_or_oversized_manifest:" +
                                         file.filename().u8string());
            std::ifstream input(file);
            return Json::parse(input);
        }

        void CheckParts(const Json& parts)
        {
            const int head = parts.at("head"), upper = parts.at("upper");
            if (head < 1 || head > 2 || upper < 1 || upper > 12 ||
                parts.at("lower").get<int>() < 1 || parts.at("lower").get<int>() > 3 ||
                (upper % 2 == 1) != (head == 1) ||
                (parts.value("headwear", 0) != 0 && parts.value("hair", 0) != 0) ||
                (head == 2 && parts.value("beard", 0) != 0) ||
                (parts.value("hair", 0) == 2 && parts.value("back", 0) != 0))
                throw std::runtime_error("appearance_violates_handoff_rules");
        }
    }

    struct ArtLibrary::State
    {
        std::filesystem::path root;
        Json slots, palettes, appearances, buildings, animations;
        std::map<std::string, std::filesystem::path> catalog;
        std::map<std::string, Json> metadata;
        std::map<std::string, std::shared_ptr<const ModelAsset>> cache;
        std::map<std::string, std::string> failed;
        std::map<int, ArtAppearance> residents, houses;
        std::map<int, const ArtAppearance*> residentAliases;
        std::map<std::string, ArtAppearance> objects;
        std::set<int> failedResidents, failedHouses;
        std::unique_ptr<ArtAppearance> playerBow;

        void MotionSpeeds(ArtAppearance& appearance, const std::string& rig) const
        {
            for (const auto& clip : animations)
                if (clip.at("rig") == rig)
                {
                    const float speed = clip.value("nominal_forward_speed_mps", 0.f);
                    if (std::isfinite(speed) && speed > 0)
                    {
                        if (clip.at("clip") == "Walk")
                            appearance.walkSpeed = speed;
                        if (clip.at("clip") == "Run")
                            appearance.runSpeed = speed;
                    }
                }
        }
    };

    std::filesystem::path ArtLibrary::FindRoot(const std::filesystem::path& overridePath)
    {
        auto find = [](const std::filesystem::path& directory) -> std::filesystem::path
        {
            if (std::filesystem::is_regular_file(directory /
                                                 "LowPoly_Erdia_v1/Data/mesh_catalog.json"))
                return directory;
            if (std::filesystem::is_regular_file(directory / "Data/npc_part_catalog.json"))
                return directory;
            if (std::filesystem::is_regular_file(directory / "Data/mesh_catalog.json"))
                return directory;
            if (!std::filesystem::is_directory(directory))
                return {};
            std::vector<std::filesystem::path> packs;
            for (const auto& entry : std::filesystem::directory_iterator(directory))
                if (entry.is_directory() &&
                    std::filesystem::is_regular_file(entry.path() / "Data/mesh_catalog.json"))
                    packs.push_back(entry.path());
            std::sort(packs.begin(), packs.end());
            return packs.empty() ? std::filesystem::path() : packs.back();
        };
        try
        {
            if (!overridePath.empty())
                return find(overridePath);
            const DWORD configuredLength = GetEnvironmentVariableW(L"GSE_ART_ROOT", nullptr, 0);
            if (configuredLength > 1 && configuredLength < 32768)
            {
                std::vector<wchar_t> configured(configuredLength);
                const DWORD read =
                    GetEnvironmentVariableW(L"GSE_ART_ROOT", configured.data(), configuredLength);
                if (read && read < configuredLength)
                    return find(configured.data());
            }
            wchar_t buffer[32768]{};
            const auto count = GetModuleFileNameW(nullptr, buffer, 32768);
            if (!count || count >= 32768)
                return {};
            auto directory = std::filesystem::path(std::wstring(buffer, count)).parent_path();
            for (int level = 0; level < 5 && !directory.empty(); ++level)
            {
                const auto pack = find(directory / "Art");
                if (!pack.empty())
                    return pack;
                directory = directory.parent_path();
            }
        }
        catch (const std::exception&)
        {
        }
        return {};
    }

    bool ArtLibrary::Open(const std::filesystem::path& root, std::string& error)
    {
        try
        {
            if (root.empty())
                throw std::runtime_error("art_pack_not_found");
            auto staged = std::make_shared<State>();
            auto selected = std::filesystem::canonical(root);
            auto base = selected;
            if (std::filesystem::is_regular_file(selected /
                                                 "LowPoly_Erdia_v1/Data/mesh_catalog.json"))
                base = selected / "LowPoly_Erdia_v1";
            else if (std::filesystem::is_regular_file(selected.parent_path() /
                                                      "LowPoly_Erdia_v1/Data/mesh_catalog.json"))
                base = selected.parent_path() / "LowPoly_Erdia_v1";
            staged->root = base;
            // Only the known sibling packs widen the root to the combined Art directory.
            if (base != selected ||
                std::filesystem::is_regular_file(
                    base.parent_path() / "LowPoly_Erdia_Animated_v2/Data/npc_part_catalog.json") ||
                std::filesystem::is_regular_file(
                    base.parent_path() / "Erdia_Stylized_Characters_v3/Data/npc_part_catalog.json") ||
                std::filesystem::is_regular_file(
                    base.parent_path() / "Erdia_Veil_Enemies_v1/Data/enemy_catalog.json"))
                staged->root = base.parent_path();
            const auto animated = staged->root / "LowPoly_Erdia_Animated_v2";
            const auto stylized = staged->root / "Erdia_Stylized_Characters_v3";
            const bool useAnimated =
                std::filesystem::is_regular_file(animated / "Data/npc_part_catalog.json");
            const bool useStylized =
                std::filesystem::is_regular_file(stylized / "Data/npc_part_catalog.json");
            const auto catalog = ReadJson(base / "Data/mesh_catalog.json");
            for (const auto& entry : catalog.at("assets"))
            {
                const auto name = entry.at("mesh").get<std::string>();
                const auto relative = std::filesystem::u8path(entry.at("file").get<std::string>());
                if (relative.is_absolute() || name.empty() || staged->catalog.count(name))
                    throw std::runtime_error("invalid_or_duplicate_catalog_entry");
                const auto path = std::filesystem::weakly_canonical(base / relative);
                const auto within = path.lexically_relative(staged->root);
                if (within.empty() || *within.begin() == ".." ||
                    !std::filesystem::is_regular_file(path))
                    throw std::runtime_error("catalog_file_missing_or_outside_pack:" + name);
                staged->catalog.emplace(name, path);
                staged->metadata.emplace(name, entry);
            }
            const auto addAsset =
                [&](const std::filesystem::path& pack, const Json& entry, const std::string& name)
            {
                const auto relative = std::filesystem::u8path(entry.at("file").get<std::string>());
                const auto path = std::filesystem::weakly_canonical(pack / relative);
                const auto within = path.lexically_relative(pack);
                if (name.empty() || relative.is_absolute() || within.empty() ||
                    *within.begin() == ".." || !std::filesystem::is_regular_file(path))
                    throw std::runtime_error("animated_catalog_outside_or_missing:" + name);
                staged->catalog[name] = path;
                staged->metadata[name] = entry;
            };
            const auto addMeshes = [&](const std::filesystem::path& pack, const Json& entries)
            {
                for (const auto& entry : entries)
                    addAsset(pack, entry, entry.at("mesh").get<std::string>());
            };
            if (useAnimated)
            {
                addMeshes(animated,
                          ReadJson(animated / "Data/creature_catalog.json").at("species"));
                staged->animations = ReadJson(animated / "Data/animation_catalog.json").at("clips");
            }
            const auto veil = staged->root / "Erdia_Veil_Enemies_v1";
            const auto enemyManifest = veil / "Data/enemy_catalog.json";
            if (std::filesystem::is_regular_file(enemyManifest))
            {
                try
                {
                    const auto enemies = ReadJson(enemyManifest);
                    for (const auto& model : VeilModels)
                    {
                        try
                        {
                            addAsset(veil, enemies.at(model.name), model.name);
                        }
                        catch (const std::exception& exception)
                        {
                            PerformanceLog::Get().Event(std::string("veil_asset_skipped name=") +
                                                        model.name + " reason=" + exception.what());
                        }
                    }
                }
                catch (const std::exception& exception)
                {
                    PerformanceLog::Get().Event(std::string("veil_catalog_skipped reason=") +
                                                exception.what());
                }
            }
            const auto characterData = useStylized ? stylized : useAnimated ? animated : base;
            const bool skinned = useStylized || useAnimated;
            if (skinned)
                addMeshes(characterData,
                          ReadJson(characterData / "Data/npc_part_catalog.json").at("parts"));
            staged->slots = ReadJson(characterData / "Data/part_indices.json").at("slots");
            staged->palettes = ReadJson(base / "Data/material_palettes.json");
            auto presets = ReadJson(characterData / (skinned ? "Data/npc_presets.json"
                                                             : "Data/npc_appearance_presets.json"));
            if (useStylized)
            {
                for (const auto& entry : presets.at("exports"))
                {
                    const auto id = entry.at("npc_id").get<std::string>();
                    addAsset(stylized, entry, "__NPC_Preset_" + id);
                }
                auto palettes = ReadJson(stylized / "Data/material_palettes.json");
                auto& materials = palettes.at("materials");
                for (const auto& material : staged->palettes.at("materials").items())
                    if (!materials.contains(material.key()))
                        materials[material.key()] = material.value();
                staged->palettes = std::move(palettes);
                const auto clips = ReadJson(stylized / "Data/animation_catalog.json").at("clips");
                for (const auto& clip : clips)
                    staged->animations.push_back(clip);
            }
            else if (useAnimated)
                staged->catalog["__NPC_Common_Animations"] =
                    animated / "Exports/NPC_Presets/SK_ER_npc_rau.glb";
            staged->appearances = std::move(presets.at("presets"));
            staged->buildings = ReadJson(base / "Data/building_prefabs.json").at("presets");
            std::set<int> identities;
            for (const auto& preset : staged->appearances)
            {
                CheckParts(preset.at("parts"));
                if (preset.contains("rosterId") &&
                    !identities.insert(preset.at("rosterId").get<int>()).second)
                    throw std::runtime_error("duplicate_roster_appearance");
                for (const auto& part : preset.at("parts").items())
                {
                    const auto& slots = staged->slots.at(part.key());
                    const auto& mesh = slots.at(std::to_string(part.value().get<int>()));
                    if (!mesh.is_null() && !staged->catalog.count(mesh.get<std::string>()))
                        throw std::runtime_error("unknown_part_mesh");
                }
            }
            state = std::move(staged);
            error.clear();
            PerformanceLog::Get().Event(
                "art_catalog meshes=" + std::to_string(state->catalog.size()) +
                " appearances=" + std::to_string(state->appearances.size()) + " characters=" +
                characterData.filename().u8string() + " root=" + state->root.u8string());
            return true;
        }
        catch (const std::exception& exception)
        {
            error = exception.what();
            return false;
        }
    }

    std::shared_ptr<const ModelAsset> ArtLibrary::Mesh(const std::string& mesh)
    {
        if (!state)
            return {};
        const auto found = state->catalog.find(mesh);
        if (found == state->catalog.end() || state->failed.count(mesh))
            return {};
        const auto cached = state->cache.find(mesh);
        if (cached != state->cache.end())
            return cached->second;
        std::string error;
        auto model = ModelAsset::Load(found->second, state->root, error);
        if (!model)
        {
            state->failed[mesh] = error;
            PerformanceLog::Get().Event("art_load_failed mesh=" + mesh + " reason=" + error);
            return {};
        }
        FrameProfiler::Get().MeshLoaded();
        PerformanceLog::Get().Event("art_load mesh=" + mesh +
                                    " primitives=" + std::to_string(model->primitives.size()) +
                                    " nodes=" + std::to_string(model->nodeCount) +
                                    " skins=" + std::to_string(model->skinCount) +
                                    " clips=" + std::to_string(model->clips.size()));
        state->cache[mesh] = model;
        return model;
    }

    bool ArtLibrary::BindAttack(ArtAppearance& appearance,
                                const char* rig,
                                const char* clip,
                                const char* marker)
    {
        const auto driver = Mesh(rig);
        if (!driver || FindModelClip(*driver, clip) < 0)
            return false;
        appearance.skeleton = driver;
        appearance.attackClip = clip;
        appearance.attackStart = 0;
        for (const auto& info : state->animations)
        {
            if (info.value("clip", "") != clip || !info.contains("markers_frames") ||
                !info["markers_frames"].contains(marker))
                continue;
            const auto& key = info["markers_frames"][marker];
            const int frame = key.is_array() ? key.at(0).get<int>() : key.get<int>();
            const float fps = info.value("fps", 24.f);
            if (fps > 0)
            {
                const int first = info.at("frames").at(0).get<int>();
                appearance.attackStart = float((std::max)(0, frame - first - 2)) / fps;
            }
            break;
        }
        return true;
    }

    const ArtAppearance* ArtLibrary::Resident(int rosterId, int heirId)
    {
        if (!state)
            return nullptr;
        // Expanded residents / successors use a stable source preset; never use vector index.
        const int key = heirId >= 0 ? -heirId - 1 : rosterId;
        const auto existing = state->residentAliases.find(key);
        if (existing != state->residentAliases.end())
            return existing->second;
        if (!state->failedResidents.insert(key).second)
            return nullptr;
        try
        {
            const Json* chosen = nullptr;
            const Json* fallback = nullptr;
            const int fallbackId = (heirId >= 0 ? heirId : (std::max)(0, rosterId)) % 42;
            for (const auto& preset : state->appearances)
                if (preset.contains("rosterId"))
                {
                    if (preset.at("rosterId").get<int>() == fallbackId)
                        fallback = &preset;
                    if (heirId < 0 && preset.at("rosterId").get<int>() == rosterId)
                        chosen = &preset;
                }
            if (!chosen)
                chosen = fallback;
            if (!chosen)
                return nullptr;
            const int sourceId = chosen->at("rosterId").get<int>();
            const auto shared = state->residents.find(sourceId);
            if (shared != state->residents.end())
                return state->residentAliases[key] = &shared->second;
            ArtAppearance result;
            state->MotionSpeeds(result, "SK_ER_NPC_Common_01");
            result.scale = chosen->value("scale", 1.f);
            if (!std::isfinite(result.scale) || result.scale <= 0 || result.scale > 10)
                throw std::runtime_error("invalid_appearance_scale");
            const bool staff = chosen->at("parts").value("hand_r", 0) == 3;
            if (staff)
                BindAttack(result, "__NPC_Preset_npc_maren", "StaffCast", "cast");
            else
                BindAttack(result, "__NPC_Preset_npc_varkan", "SwordSlash", "active");
            if (chosen->contains("story_npc_id"))
            {
                const auto model =
                    Mesh("__NPC_Preset_" + chosen->at("story_npc_id").get<std::string>());
                if (model && !model->skins.empty())
                {
                    if (!result.skeleton)
                        result.skeleton = model;
                    result.parts.push_back({model, ModelIdentity()});
                    return state->residentAliases[key] =
                               &state->residents.emplace(sourceId, std::move(result)).first->second;
                }
            }
            const char* driver = state->catalog.count("__NPC_Preset_npc_rau")
                                     ? "__NPC_Preset_npc_rau"
                                     : "__NPC_Common_Animations";
            if (!result.skeleton && state->catalog.count(driver))
            {
                result.skeleton = Mesh(driver);
                if (!result.skeleton)
                    return nullptr;
            }
            for (const auto& part : chosen->at("parts").items())
            {
                const auto& entry =
                    state->slots.at(part.key()).at(std::to_string(part.value().get<int>()));
                if (entry.is_null())
                    continue;
                const auto mesh = Mesh(entry.get<std::string>());
                if (!mesh)
                    return nullptr;
                result.parts.push_back({mesh, ModelIdentity()}); // Preserve the shared foot origin.
            }
            const int palette = chosen->value("palette_index", 0);
            for (const auto& option : state->palettes.at("npc_palettes"))
                if (option.at("index").get<int>() == palette)
                    for (const auto& replacement : option.at("replacements").items())
                    {
                        const auto name = replacement.value().get<std::string>();
                        ModelMaterial material;
                        material.name = name;
                        material.base = state->palettes.at("materials")
                                            .at(name)
                                            .at("base_color_linear")
                                            .get<std::array<float, 4>>();
                        result.replacements["M_ER_" + replacement.key()] = material;
                    }
            return state->residentAliases[key] =
                       &state->residents.emplace(sourceId, std::move(result)).first->second;
        }
        catch (const std::exception& exception)
        {
            PerformanceLog::Get().Event(std::string("art_appearance_failed reason=") +
                                        exception.what());
            return nullptr;
        }
    }

    const ArtAppearance* ArtLibrary::Player(bool melee)
    {
        const auto* base = Resident(4);
        if (!base || melee || !state->catalog.count("__NPC_Preset_npc_sera"))
            return base;
        if (state->playerBow)
            return state->playerBow.get();

        const auto axe = Mesh("SM_ER_NPC_HandR_Axe_01");
        const auto bow = Mesh("SM_ER_NPC_HandR_Bow_01");
        if (!axe || !bow)
            return base;
        auto ranged = *base;
        const auto hand = std::find_if(ranged.parts.begin(),
                                       ranged.parts.end(),
                                       [&](const ArtPart& part)
                                       {
                                           return part.model == axe;
                                       });
        if (hand == ranged.parts.end() ||
            !BindAttack(ranged, "__NPC_Preset_npc_sera", "BowDrawRelease", "release"))
            return base;
        hand->model = bow;
        state->playerBow = std::make_unique<ArtAppearance>(std::move(ranged));
        return state->playerBow.get();
    }

    const ArtAppearance* ArtLibrary::Building(int town)
    {
        if (!state)
            return nullptr;
        const auto existing = state->houses.find(town);
        if (existing != state->houses.end())
            return &existing->second;
        if (!state->failedHouses.insert(town).second)
            return nullptr;
        try
        {
            for (const auto& recipe : state->buildings)
            {
                if (recipe.at("town_index").get<int>() != town)
                    continue;
                ArtAppearance house;
                for (const auto& node : recipe.at("nodes"))
                {
                    auto mesh = Mesh(node.at("mesh").get<std::string>());
                    if (!mesh)
                        return nullptr;
                    const auto position = node.at("position").get<std::array<float, 3>>();
                    const float angle = node.at("rotation_z");
                    // Blender (x,y,z) -> glTF (x,z,-y); rotation about glTF Y.
                    const float c = std::cos(angle), s = std::sin(angle);
                    auto transform = ModelIdentity();
                    transform[0] = c;
                    transform[2] = -s;
                    transform[8] = s;
                    transform[10] = c;
                    transform[12] = position[0];
                    transform[13] = position[2];
                    transform[14] = -position[1];
                    house.parts.push_back({mesh, transform});
                }
                for (const auto& option : state->palettes.at("town_themes"))
                    if (option.at("index").get<int>() ==
                        recipe.at("material_theme_index").get<int>())
                        for (const auto& replacement : option.at("replacements").items())
                        {
                            const auto name = replacement.value().get<std::string>();
                            ModelMaterial material;
                            material.name = name;
                            material.base = state->palettes.at("materials")
                                                .at(name)
                                                .at("base_color_linear")
                                                .get<std::array<float, 4>>();
                            house.replacements["M_ER_" + replacement.key()] = material;
                        }
                return &state->houses.emplace(town, std::move(house)).first->second;
            }
        }
        catch (const std::exception& exception)
        {
            PerformanceLog::Get().Event(std::string("art_building_failed reason=") +
                                        exception.what());
        }
        return nullptr;
    }

    std::size_t ArtLibrary::CatalogSize() const
    {
        return state ? state->catalog.size() : 0;
    }

    const ArtAppearance* ArtLibrary::Object(const std::string& mesh)
    {
        if (!state)
            return nullptr;
        const auto existing = state->objects.find(mesh);
        if (existing != state->objects.end())
            return &existing->second;
        const auto model = Mesh(mesh);
        if (!model)
            return nullptr;
        ArtAppearance appearance;
        appearance.parts.push_back({model, ModelIdentity()});
        if (!model->skins.empty())
            appearance.skeleton = model;
        const auto metadata = state->metadata.find(mesh);
        if (metadata != state->metadata.end() && metadata->second.contains("rig"))
            state->MotionSpeeds(appearance, metadata->second.at("rig").get<std::string>());
        return &state->objects.emplace(mesh, std::move(appearance)).first->second;
    }

    const ArtAppearance* ArtLibrary::Creature(int species)
    {
        static const char* names[] = {"AshHound", "Wolf", "Boar", "Bear", "Deer", "Goat", "Hare"};
        if (species < 0 || species >= 7)
            return nullptr;
        return Object(std::string("SM_ER_MOB_") + names[species] + "_01");
    }

    const ArtAppearance* ArtLibrary::VeilEnemy(bool ranged)
    {
        if (!state)
            return nullptr;
        const auto& entry = VeilModels[ranged ? 1 : 0];
        const auto cached = state->objects.find(entry.name);
        if (cached != state->objects.end())
            return &cached->second;
        const auto model = Mesh(entry.name);
        if (!model)
            return nullptr;
        const int attack = FindModelClip(*model, entry.attack);
        if (model->skins.empty() || FindModelClip(*model, "Idle") < 0 ||
            FindModelClip(*model, "Walk") < 0 || FindModelClip(*model, "Run") < 0 ||
            attack < 0 || model->clips[attack].duration <= entry.impactTime)
        {
            state->failed[entry.name] = "veil_rig_or_clips_missing";
            PerformanceLog::Get().Event(std::string("veil_rig_or_clips_missing name=") + entry.name);
            return nullptr;
        }

        ArtAppearance appearance;
        appearance.parts.push_back({model, ModelIdentity()});
        appearance.skeleton = model;
        // These in-place clips switch to a run at the existing enemy chase speeds.
        appearance.walkSpeed = 2.6f;
        appearance.runSpeed = 4.6f;
        appearance.runThreshold = 1.65f;
        appearance.attackClip = entry.attack;
        appearance.attackImpact = entry.impactTime;
        return &state->objects.emplace(entry.name, std::move(appearance)).first->second;
    }

    std::filesystem::path ArtLibrary::Root() const
    {
        return state ? state->root : std::filesystem::path();
    }

    bool ArtLibrary::Socket(const std::string& mesh,
                            const std::string& socket,
                            ModelPoint& point) const
    {
        if (!state)
            return false;
        try
        {
            const auto found = state->metadata.find(mesh);
            if (found == state->metadata.end() || !found->second.contains("sockets") ||
                !found->second.at("sockets").contains(socket))
                return false;
            const auto p = found->second.at("sockets").at(socket).get<ModelPoint>();
            point = {{p[0], p[2], -p[1]}};
            return true;
        }
        catch (const std::exception&)
        {
            return false;
        }
    }
}
