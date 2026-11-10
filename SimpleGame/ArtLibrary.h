#pragma once
#include "ModelAsset.h"
#include <map>

namespace prototype
{
    struct ArtPart
    {
        std::shared_ptr<const ModelAsset> model;
        ModelMatrix transform = ModelIdentity();
    };

    struct ArtAppearance
    {
        std::vector<ArtPart> parts;
        std::map<std::string, ModelMaterial> replacements;
        std::shared_ptr<const ModelAsset> skeleton; // One animation driver for all modular parts.
        float scale = 1;
        float walkSpeed = .31641f, runSpeed = 1.29825f; // Authored nominal meters/second.
        float runThreshold = 0; // World units per second. Zero uses the shared default.
        std::string attackClip;
        float attackStart = 0, attackImpact = 0;
    };

    class ArtLibrary
    {
    public:
        bool Open(const std::filesystem::path& root, std::string& error);
        static std::filesystem::path FindRoot(const std::filesystem::path& overridePath = {});
        std::shared_ptr<const ModelAsset> Mesh(const std::string& mesh);
        const ArtAppearance* Resident(int rosterId, int heirId = -1);
        const ArtAppearance* Player(bool melee);
        const ArtAppearance* Building(int town);
        const ArtAppearance* Creature(int species);
        const ArtAppearance* VeilEnemy(bool ranged);
        const ArtAppearance* Object(const std::string& mesh);
        std::size_t CatalogSize() const;
        std::filesystem::path Root() const;
        bool Socket(const std::string& mesh, const std::string& socket, ModelPoint& point) const;

    private:
        struct State;
        std::shared_ptr<State> state;
        bool BindAttack(ArtAppearance& appearance,
                        const char* rig,
                        const char* clip,
                        const char* marker);
    };
}
