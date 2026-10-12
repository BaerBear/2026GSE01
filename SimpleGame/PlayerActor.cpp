#include "PlayerActor.h"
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

    PlayerActor::PlayerActor()
    {
        position = Position();
    }

    UpdatePhase PlayerActor::Phase() const
    {
        return UpdatePhase::Player;
    }

    void PlayerActor::Update(const ActorUpdateContext& context)
    {
        if (!context.world || health <= 0)
            return;
        auto& world = *context.world;
        auto& fight = world.combat;
        const float dt = context.dt, sx = context.screenX, sy = context.screenY;
        const bool running = context.running, resting = context.resting;
        fight.invulnerable = (std::max)(0.f, fight.invulnerable - dt);
        fight.magnetTime = (std::max)(0.f, fight.magnetTime - dt);
        if (sx != 0 || sy != 0)
        {
            float dx = sx + sy, dy = sy - sx, len = std::sqrt(dx * dx + dy * dy);
            float speed = running ? 3.8f : 2.1f;
            dx = dx / len * speed * dt;
            dy = dy / len * speed * dt;
            Position before = WorldPosition(), candidate = WorldPosition();
            candidate.x += dx;
            if (world.CanOccupy(candidate))
            {
                candidate.Normalize();
                SetWorldPosition(candidate);
            }
            candidate = WorldPosition();
            candidate.y += dy;
            if (world.CanOccupy(candidate))
            {
                candidate.Normalize();
                SetWorldPosition(candidate);
            }
            if (Distance(before, WorldPosition()) > .001f)
            {
                if (running)
                    world.life.running += dt;
                else
                    world.life.walking += dt;
            }
        }
        world.Stream();
        float fire = world.NearestFire();
        if (resting && fire < 2.5f && sx == 0 && sy == 0)
        {
            world.life.resting += dt;
            health = (std::min)(fight.MaximumHealth(), health + 12 * dt);
        }
        else if (fire > 5.f && !LevelOne::InRegion(WorldPosition()))
            health = (std::max)(0.f, health - dt * .55f);
        world.life.emotions[world.feeling] += dt;

        if (health <= 0)
            return;
        if (LevelOne::InRegion(WorldPosition()))
        {
            fight.PrepareNavigation(world);
            AutoAttack(world, dt);
        }
    }

    void PlayerActor::AutoAttack(PrototypeWorld& world, float dt)
    {
        auto& fight = world.combat;
        fight.shotCooldown = (std::max)(0.f, fight.shotCooldown - dt);
        if (fight.autoAttack && fight.shotCooldown <= 0 &&
            Distance(world.Player().WorldPosition(), LevelOne::Camp()) >= 3.3f)
        {
            const EnemyActor* target = nullptr;
            float nearest = fight.AttackRange();
            for (const auto& enemy : fight.enemies)
            {
                const float distance =
                    Distance(world.Player().WorldPosition(), enemy.WorldPosition());
                if (world.Scene().Enabled(enemy.Id()) && enemy.health > 0 && distance <= nearest &&
                    fight.Visible(world, world.Player().WorldPosition(), enemy.WorldPosition()))
                {
                    nearest = distance;
                    target = &enemy;
                }
            }
            if (target)
            {
                ProjectileActor shot;
                shot.SetWorldPosition(world.Player().WorldPosition());
                const float distance = (std::max)(.001f, nearest);
                shot.dx =
                    (X(target->WorldPosition()) - X(world.Player().WorldPosition())) / distance;
                shot.dy =
                    (Y(target->WorldPosition()) - Y(world.Player().WorldPosition())) / distance;
                shot.remaining = fight.AttackRange();
                shot.damage = fight.Damage();
                world.Scene().Create<ProjectileActor>(0, shot);
                fight.shotCooldown = fight.ShotInterval();
            }
        }
    }
}
