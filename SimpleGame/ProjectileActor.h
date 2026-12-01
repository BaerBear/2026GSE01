#pragma once

#include "Actor.h"
#include <array>

namespace prototype
{
    class ProjectileActor : public Actor
    {
    public:
        float dx = 0;
        float dy = 0;
        float remaining = 0;
        float damage = 0;
        std::uint64_t enemySource = 0;
        int targetCitizen = -1;
        float speed = 11.f;
        int pierces = 0;
        float blastRadius = 0;

        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;

    private:
        std::array<ActorId, 5> hitActors{};
        std::size_t hitCount = 0;
    };

    class BlastActor : public Actor
    {
    public:
        float radius = 1;
        float age = 0;
        bool soul = false;
        static constexpr float Lifetime = .3f;
        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;
    };
}
