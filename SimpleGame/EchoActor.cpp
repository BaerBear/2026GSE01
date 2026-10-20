#include "EchoActor.h"
#include "PrototypeWorld.h"
#include <cmath>

namespace prototype
{
    EchoActor::EchoActor()
    {
        kind = SceneryKind::Soul;
    }

    UpdatePhase EchoActor::Phase() const
    {
        return UpdatePhase::Ambient;
    }

    void EchoActor::Update(const ActorUpdateContext& context)
    {
        if (!context.world || record >= context.world->echoes.size())
            return;
        auto& world = *context.world;
        const Echo& echo = world.echoes[record];
        Position p = echo.birth;
        int pattern = echo.inherited.Pattern();
        float radius = pattern == 0 ? .45f : (pattern == 1 ? .75f : 1.f);
        float phase = float(std::fmod(
            world.clock * (pattern == 2 ? .8 : .3) + double(record % 100) * 2.4, 6.2831853));
        p.x += std::cos(phase) * radius;
        p.y += std::sin(phase) * radius;
        p.Normalize();
        // A floating remnant has no collision and remains confined to its own grave.
        SetWorldPosition(p);
    }
}
