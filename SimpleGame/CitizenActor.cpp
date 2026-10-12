#include "CitizenActor.h"
#include "PrototypeWorld.h"

namespace prototype
{
    UpdatePhase CitizenActor::Phase() const
    {
        return UpdatePhase::Ambient;
    }

    void CitizenActor::Update(const ActorUpdateContext& context)
    {
        if (!context.world || record >= context.world->society.citizens.size())
            return;
        context.world->society.UpdateCitizen(*context.world, record, context.dt);
        SetWorldPosition(context.world->society.citizens[record].position);
    }
}
