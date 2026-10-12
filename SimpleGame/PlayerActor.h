#pragma once

#include "Actor.h"

namespace prototype
{
    class PlayerActor : public Actor
    {
    public:
        PlayerActor();
        float health = 100;

        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;

    private:
        void AutoAttack(PrototypeWorld& world, float dt);
    };
}
