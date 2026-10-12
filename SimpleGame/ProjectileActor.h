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

        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;
    };
}
