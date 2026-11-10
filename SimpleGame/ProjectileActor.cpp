#include "ProjectileActor.h"
#include "PrototypeWorld.h"
#include <algorithm>
#include <cmath>

namespace prototype
{

    UpdatePhase ProjectileActor::Phase() const
    {
        return enemySource ? UpdatePhase::Enemy : UpdatePhase::Projectile;
    }

    void ProjectileActor::Update(const ActorUpdateContext& context)
    {
        if (!context.world)
            return;
        auto& world = *context.world;
        auto& fight = world.combat;
        const float dt = context.dt;
        if (!enemySource && world.Player().health <= 0)
            return;
        if (!enemySource && !LevelOne::InRegion(world.Player().WorldPosition()))
        {
            world.Scene().Destroy(Id());
            return;
        }

        const float travel = (std::min)(remaining, dt * speed);
        const int steps = (std::max)(1, int(std::ceil(travel / .1f)));
        for (int i = 0; i < steps && remaining > 0; ++i)
        {
            Position next = WorldPosition();
            next.x += dx * travel / steps;
            next.y += dy * travel / steps;
            next.Normalize();
            SetWorldPosition(next);
            remaining -= travel / steps;
            if (enemySource ? !world.society.CanStand(next, 0) : world.Blocked(next))
            {
                remaining = 0;
                break;
            }
            if (enemySource)
            {
                if (targetCitizen < 0)
                {
                    if (world.Player().health > 0 && world.deathEffect <= 0 &&
                        Distance(next, world.Player().WorldPosition()) < .48f)
                    {
                        if (fight.invulnerable <= 0)
                            world.CloseDialogue();
                        fight.Hurt(world, damage);
                        remaining = 0;
                    }
                }
                else if (targetCitizen < int(world.society.citizens.size()) &&
                         world.society.citizens[targetCitizen].health > 0 &&
                         Distance(next, world.society.citizens[targetCitizen].position) < .48f)
                {
                    world.society.MonsterDamage(
                        world, std::size_t(targetCitizen), damage, enemySource);
                    remaining = 0;
                }
                continue;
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
