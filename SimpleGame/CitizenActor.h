#pragma once
#include "Actor.h"
#include <cstddef>

namespace prototype
{
    // Scene proxy for a durable citizen record. The simulation owns history even after death.
    class CitizenActor : public Actor
    {
    public:
        std::size_t record = 0;
        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;
    };
}
