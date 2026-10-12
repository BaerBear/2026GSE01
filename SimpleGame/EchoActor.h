#pragma once

#include "WorldActors.h"

namespace prototype
{
    class EchoActor : public SceneryActor
    {
    public:
        EchoActor();
        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;
    };
}
