#include "ProjectileActor.h"
#include "PrototypeWorld.h"
#include <algorithm>
#include <cmath>

namespace prototype
{

    UpdatePhase ProjectileActor::Phase() const
    {
        return UpdatePhase::Projectile;
    }

    void ProjectileActor::Update(const ActorUpdateContext& context)
    {
        if (!context.world)
            return;
        auto& world = *context.world;
        auto& fight = world.combat;
        const float dt = context.dt;
        if (world.Player().health <= 0)
            return;
        if (!LevelOne::InRegion(world.Player().WorldPosition()))
        {
            world.Scene().Destroy(Id());
            return;
        }

        const float travel = (std::min)(remaining, dt * 11.f);
        const int steps = (std::max)(1, int(std::ceil(travel / .1f)));
        for (int i = 0; i < steps && remaining > 0; ++i)
        {
            Position next = WorldPosition();
            next.x += dx * travel / steps;
            next.y += dy * travel / steps;
            next.Normalize();
            SetWorldPosition(next);
            remaining -= travel / steps;
            if (world.Blocked(WorldPosition()))
            {
                remaining = 0;
                break;
            }
            for (auto& enemy : fight.enemies)
            {
                if (world.Scene().Enabled(enemy.Id()) && enemy.health > 0 &&
                    Distance(enemy.WorldPosition(), WorldPosition()) < (enemy.boss ? .65f : .42f))
                {
                    enemy.TakeDamage(world, damage);
                    remaining = 0;
                    break;
                }
            }
        }

        if (remaining <= .0001f)
            world.Scene().Destroy(Id());
    }

}
