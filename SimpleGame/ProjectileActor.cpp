#include "ProjectileActor.h"
#include "PrototypeWorld.h"
#include <algorithm>
#include <cmath>

namespace prototype
{
    UpdatePhase BlastActor::Phase() const
    {
        return UpdatePhase::Ambient;
    }

    void BlastActor::Update(const ActorUpdateContext& context)
    {
        age += context.dt;
        if (context.world && age >= Lifetime)
            context.world->Scene().Destroy(Id());
    }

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
            EnemyActor* victim = nullptr;
            for (auto& enemy : fight.enemies)
            {
                if (world.Scene().Enabled(enemy.Id()) && enemy.health > 0 &&
                    Distance(enemy.WorldPosition(), WorldPosition()) < (enemy.boss ? .65f : .42f) &&
                    std::find(hitActors.begin(), hitActors.begin() + hitCount, enemy.Id()) ==
                        hitActors.begin() + hitCount)
                {
                    victim = &enemy;
                    break;
                }
            }
            if (!victim)
                continue;
            const auto impact = victim->WorldPosition();
            const auto victimId = victim->Id();
            std::array<ActorId, LevelOne::RegularEnemyLimit + 1> splash{};
            std::size_t splashCount = 0;
            if (blastRadius > 0)
            {
                auto& effect = world.Scene().Create<BlastActor>(0);
                effect.SetWorldPosition(impact);
                effect.radius = blastRadius;
                for (const auto& enemy : fight.enemies)
                    if (enemy.Id() != victimId && enemy.health > 0 &&
                        world.Scene().Enabled(enemy.Id()) &&
                        Distance(enemy.WorldPosition(), impact) <= blastRadius &&
                        fight.Visible(world, impact, enemy.WorldPosition()) &&
                        splashCount < splash.size())
                        splash[splashCount++] = enemy.Id();
            }
            // Resolve through IDs after traversal so kills can safely remove scene actors.
            victim->TakeDamage(world, damage);
            for (std::size_t j = 0; j < splashCount; ++j)
            {
                auto enemy = static_cast<EnemyActor*>(world.Scene().Find(splash[j]));
                if (enemy)
                    enemy->TakeDamage(world, damage * .65f);
            }
            hitActors[hitCount++] = victimId;
            if (pierces <= 0 || hitCount == hitActors.size())
                remaining = 0;
            else
                --pierces;
        }

        if (remaining <= .0001f)
            world.Scene().Destroy(Id());
    }

}
