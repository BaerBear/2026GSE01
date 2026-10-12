#include "EchoActor.h"
#include "PrototypeWorld.h"
#include <cmath>

namespace prototype
{
    EchoActor::EchoActor()
    {
        kind = SceneryKind::Echo;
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
        if (world.Player().health <= 0)
            return;

        const Echo& echo = world.echoes[record];
        Position p = echo.birth;
        int pattern = echo.inherited.Pattern();
        float radius = pattern == 0 ? .2f : (pattern == 1 ? .85f : 1.3f);
        float phase = float(std::fmod(
            world.clock * (pattern == 2 ? .8 : .3) + double(record % 100) * 2.4, 6.2831853));
        p.x += std::cos(phase) * radius;
        p.y += std::sin(phase) * radius;
        p.Normalize();
        // Sweep from birth to avoid crossing an obstacle on a wandering arc.
        float dx = float(p.cx - echo.birth.cx) * ChunkSize + p.x - echo.birth.x;
        float dy = float(p.cy - echo.birth.cy) * ChunkSize + p.y - echo.birth.y;
        for (int i = 1; i <= 10; ++i)
        {
            Position test = echo.birth;
            test.x += dx * i / 10;
            test.y += dy * i / 10;
            if (world.Blocked(test))
            {
                position = echo.birth;
                return;
            }
        }
        position = p;
    }
}
