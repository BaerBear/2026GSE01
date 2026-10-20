#include "EnemyActor.h"
#include "PrototypeWorld.h"
#include <algorithm>
#include <cmath>

namespace prototype
{
    namespace
    {
        float X(const Position& p)
        {
            return float(p.cx * ChunkSize) + p.x;
        }

        float Y(const Position& p)
        {
            return float(p.cy * ChunkSize) + p.y;
        }
    }

    UpdatePhase EnemyActor::Phase() const
    {
        return UpdatePhase::Enemy;
    }

    void EnemyActor::Update(const ActorUpdateContext& context)
    {
        if (!context.world)
            return;
        auto& world = *context.world;
        auto& fight = world.combat;
        const float dt = context.dt;
        if (world.Player().health <= 0 || !LevelOne::InRegion(world.Player().WorldPosition()))
            return;
        const auto location = WorldPosition();
        if (!world.chunks.count({location.cx, location.cy}) ||
            Distance(location, world.Player().WorldPosition()) > ChunkSize * 2)
            return;

        flash = (std::max)(0.f, flash - dt);
        cooldown = (std::max)(0.f, cooldown - dt);
        if (health <= 0)
            return;
        if (warning > 0)
        {
            warning = (std::max)(0.f, warning - dt);
            if (warning <= 0)
            {
                const float radius = boss ? 2.2f : .9f;
                if (Distance(world.Player().WorldPosition(), strike) < radius)
                    fight.Hurt(world, boss ? 28.f : 9.f);
                cooldown = boss ? (health < maximumHealth * .5f ? 2.f : 3.f) : 1.2f;
            }
            return;
        }
        if (Distance(world.Player().WorldPosition(), LevelOne::Camp()) < 3.3f ||
            SettlementWorld::TownAt(world.Player().WorldPosition()) >= 0)
            return;
        const float distance = Distance(world.Player().WorldPosition(), WorldPosition());
        if (cooldown <= 0 && distance < (boss ? 4.8f : 1.f) &&
            fight.Visible(world, WorldPosition(), world.Player().WorldPosition()))
        {
            strike = world.Player().WorldPosition();
            warning = boss ? 1.1f : .5f;
            return;
        }
        const Position target = fight.ChaseTarget(world, WorldPosition());
        float dx = X(target) - X(WorldPosition());
        float dy = Y(target) - Y(WorldPosition());
        float length = std::sqrt(dx * dx + dy * dy);
        float speed = boss ? 1.f : 1.15f;
        if (boss && health < maximumHealth * .5f)
            speed = 1.45f;
        if (length > .05f)
        {
            float step = (std::min)(length, speed * dt);
            Position next = WorldPosition();
            fight.Move(world, next, dx / length * step, dy / length * step);
            if (Distance(next, LevelOne::Camp()) >= 3.6f && SettlementWorld::TownAt(next) < 0)
                SetWorldPosition(next);
        }
    }

    void EnemyActor::TakeDamage(PrototypeWorld& world, float amount)
    {
        if (health <= 0 || !world.Scene().Enabled(Id()))
            return;
        health -= amount;
        flash = .15f;
        if (health <= 0)
        {
            world.combat.Defeat(world, *this);
            world.Scene().Destroy(Id());
        }
    }

}
