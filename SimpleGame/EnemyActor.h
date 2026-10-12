#pragma once

#include "Actor.h"

namespace prototype
{
    class EnemyActor : public Actor
    {
    public:
        Position strike;
        bool boss = false;
        float health = 32;
        float maximumHealth = 32;
        float cooldown = 1;
        float warning = 0;
        float flash = 0;

        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;
        void TakeDamage(PrototypeWorld& world, float amount);
    };
}
