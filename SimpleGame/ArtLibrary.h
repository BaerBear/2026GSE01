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
        float scale = 1;
    };

    class ArtLibrary
    {
    public:
        bool Open(const std::filesystem::path& root, std::string& error);
        static std::filesystem::path FindRoot(const std::filesystem::path& overridePath = {});
        std::shared_ptr<const ModelAsset> Mesh(const std::string& mesh);
        const ArtAppearance* Resident(int rosterId, int heirId = -1);
        const ArtAppearance* Building(int town);
        std::size_t CatalogSize() const;
        std::filesystem::path Root() const;
        bool Socket(const std::string& mesh, const std::string& socket, ModelPoint& point) const;

    private:
        struct State;
        std::shared_ptr<State> state;
    };
}
