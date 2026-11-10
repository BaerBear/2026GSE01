#pragma once

#include "Actor.h"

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

        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;
    };
}
