#include "EnemyActor.h"
#include "PrototypeWorld.h"
#include "PerformanceLog.h"
#include <algorithm>
#include <cmath>

namespace prototype
{
    float EnemyActor::DetectionRange() const
    {
        return boss ? 10.f : 7.f;
    }

    bool EnemyActor::Engaged() const
    {
        return warning > 0 || targetKind != EnemyTarget::None || behavior == EnemyBehavior::Chase;
    }

    const char* EnemyActor::BehaviorName(EnemyBehavior value)
    {
        switch (value)
        {
        case EnemyBehavior::Patrol:
            return "patrol";
        case EnemyBehavior::Chase:
            return "chase";
        case EnemyBehavior::Windup:
            return "windup";
        case EnemyBehavior::Return:
            return "return";
        }
        return "unknown";
    }

    void EnemyActor::SetBehavior(EnemyBehavior value)
    {
        if (behavior != value)
            PerformanceLog::Get().Event("enemy_behavior id=" + std::to_string(Id()) +
                                        " state=" + BehaviorName(value) +
                                        " target_kind=" + std::to_string(int(targetKind)) +
                                        " target_npc=" + std::to_string(targetCitizen));
        behavior = value;
    }

    void EnemyActor::ResetBrain(Position origin)
    {
        origin.Normalize();
        home = patrol = lastSeen = origin;
        brainReady = true;
        targetKind = EnemyTarget::None;
        targetCitizen = -1;
        warning = perception = memory = patrolWait = repath = 0;
        route.clear();
        waypoint = 0;
        SetBehavior(EnemyBehavior::Patrol);
    }

    bool EnemyActor::TargetPosition(const PrototypeWorld& world, Position& position) const
    {
        if (targetKind == EnemyTarget::Player)
        {
            if (world.Player().health <= 0 || world.deathEffect > 0 ||
                !world.Scene().Enabled(world.Player().Id()))
                return false;
            position = world.Player().WorldPosition();
        }
        else if (targetKind == EnemyTarget::Citizen && targetCitizen >= 0 &&
                 targetCitizen < int(world.society.citizens.size()) &&
                 world.society.citizens[targetCitizen].health > 0)
            position = world.society.citizens[targetCitizen].position;
        else
            return false;
        return SettlementWorld::InSociety(position) && SettlementWorld::TownAt(position) < 0;
    }

    void EnemyActor::Perceive(PrototypeWorld& world)
    {
        const auto oldKind = targetKind;
        const int oldCitizen = targetCitizen;
        Position current;
        if (!TargetPosition(world, current) ||
            Distance(WorldPosition(), current) > DetectionRange() + 3)
        {
            targetKind = EnemyTarget::None;
            targetCitizen = -1;
            memory = 0;
        }
        else if (world.society.CanSee(WorldPosition(), current))
        {
            lastSeen = current;
            memory = 2;
        }
        else if (memory <= 0)
        {
            targetKind = EnemyTarget::None;
            targetCitizen = -1;
        }
        float nearest = targetKind == EnemyTarget::None
                            ? DetectionRange()
                            : Distance(WorldPosition(), lastSeen) * .75f;
        auto choose = [&](EnemyTarget kind, int citizen, Position candidate)
        {
            const float distance = Distance(WorldPosition(), candidate);
            if (distance > nearest || distance > DetectionRange() ||
                SettlementWorld::TownAt(candidate) >= 0 ||
                !world.society.CanSee(WorldPosition(), candidate))
                return;
            nearest = distance;
            targetKind = kind;
            targetCitizen = citizen;
            lastSeen = candidate;
            memory = 2;
        };
        if (world.Player().health > 0 && world.deathEffect <= 0 &&
            world.Scene().Enabled(world.Player().Id()))
            choose(EnemyTarget::Player, -1, world.Player().WorldPosition());
        for (std::size_t i = 0; i < world.society.citizens.size(); ++i)
            if (world.society.citizens[i].health > 0)
                choose(EnemyTarget::Citizen, int(i), world.society.citizens[i].position);
        if (oldKind != targetKind || oldCitizen != targetCitizen)
            PerformanceLog::Get().Event("enemy_target id=" + std::to_string(Id()) +
                                        " kind=" + std::to_string(int(targetKind)) +
                                        " citizen=" + std::to_string(targetCitizen));
    }

    void EnemyActor::Travel(PrototypeWorld& world, Position destination, float speed, float dt)
    {
        repath = (std::max)(0.f, repath - dt);
        if (repath <= 0)
        {
            if (world.society.PlanPath(WorldPosition(), destination, route, true))
            {
                waypoint = 0;
                repath = .8f;
            }
            else
                repath = .05f + float(Id() % 5) * .03f;
        }
        float budget = speed * dt;
        while (budget > .0001f && waypoint < route.size())
        {
            const auto goal = route[waypoint], p = WorldPosition();
            const float distance = Distance(p, goal), step = (std::min)({distance, budget, .1f});
            auto next = p;
            if (distance > .0001f)
            {
                next.x += (float(goal.cx - p.cx) * ChunkSize + goal.x - p.x) / distance * step;
                next.y += (float(goal.cy - p.cy) * ChunkSize + goal.y - p.y) / distance * step;
                next.Normalize();
                if (!world.society.CanStand(next) || SettlementWorld::TownAt(next) >= 0)
                {
                    route.clear();
                    waypoint = 0;
                    break;
                }
                SetWorldPosition(next);
            }
            budget -= step;
            if (distance <= step + .0001f)
                ++waypoint;
        }
    }

    void EnemyActor::UpdateBrain(const ActorUpdateContext& context)
    {
        if (!context.world || health <= 0)
            return;
        auto& world = *context.world;
        const float dt = context.dt;
        if (!brainReady)
            ResetBrain(WorldPosition());
        flash = (std::max)(0.f, flash - dt);
        cooldown = (std::max)(0.f, cooldown - dt);
        memory = (std::max)(0.f, memory - dt);
        perception -= dt;
        if (warning > 0)
        {
            SetBehavior(EnemyBehavior::Windup);
            warning = (std::max)(0.f, warning - dt);
            if (warning <= 0)
            {
                Position victim;
                if (TargetPosition(world, victim) &&
                    Distance(victim, strike) < (boss ? 2.2f : .9f) &&
                    world.society.CanSee(WorldPosition(), victim))
                {
                    if (targetKind == EnemyTarget::Player)
                    {
                        world.CloseDialogue();
                        world.combat.Hurt(world, boss ? 28.f : 9.f);
                    }
                    else
                        world.society.MonsterDamage(
                            world, std::size_t(targetCitizen), boss ? 28.f : 9.f, Id());
                }
                cooldown = boss ? 2.5f : 1.2f;
                SetBehavior(EnemyBehavior::Chase);
            }
            return;
        }
        if (Distance(WorldPosition(), home) > (boss ? 22.f : 14.f))
        {
            targetKind = EnemyTarget::None;
            targetCitizen = -1;
            SetBehavior(EnemyBehavior::Return);
        }
        if (behavior == EnemyBehavior::Return)
        {
            if (Distance(WorldPosition(), home) > 1)
            {
                Travel(world, home, boss ? 1.2f : 1.4f, dt);
                return;
            }
            SetBehavior(EnemyBehavior::Patrol);
        }
        if (perception <= 0)
        {
            Perceive(world);
            perception = .35f;
        }
        Position victim;
        if (targetKind != EnemyTarget::None && TargetPosition(world, victim) && memory > 0)
        {
            SetBehavior(EnemyBehavior::Chase);
            if (cooldown <= 0 && Distance(WorldPosition(), victim) < (boss ? 4.8f : 1.f) &&
                world.society.CanSee(WorldPosition(), victim))
            {
                strike = victim;
                warning = boss ? 1.1f : .5f;
                SetBehavior(EnemyBehavior::Windup);
                return;
            }
            Travel(
                world, lastSeen, boss ? (health < maximumHealth * .5f ? 1.45f : 1.f) : 1.15f, dt);
            return;
        }
        targetKind = EnemyTarget::None;
        targetCitizen = -1;
        SetBehavior(EnemyBehavior::Patrol);
        patrolWait = (std::max)(0.f, patrolWait - dt);
        if (Distance(WorldPosition(), patrol) < .35f || route.empty())
        {
            if (patrolWait > 0)
                return;
            for (int attempt = 0; attempt < 12; ++attempt)
            {
                const auto hash = WorldHash(std::int64_t(Id() + ++patrolSequence),
                                            std::int64_t(world.combat.seed % 1000000007));
                const float angle = float(hash % 6283) * .001f,
                            radius = 2 + float((hash >> 16) % 400) * .01f;
                auto candidate = home;
                candidate.x += std::cos(angle) * radius;
                candidate.y += std::sin(angle) * radius;
                candidate.Normalize();
                candidate.x = std::floor(candidate.x) + .5f;
                candidate.y = std::floor(candidate.y) + .5f;
                if (SettlementWorld::TownAt(candidate) < 0 && world.society.CanStand(candidate))
                {
                    patrol = candidate;
                    repath = 0;
                    break;
                }
            }
            patrolWait = 1.5f;
        }
        Travel(world, patrol, boss ? .6f : .75f, dt);
    }

    void EnemyActor::TakeDamageFromNpc(PrototypeWorld& world, float amount, std::size_t citizen)
    {
        if (health <= 0 || !world.Scene().Enabled(Id()) || citizen >= world.society.citizens.size())
            return;
        health = (std::max)(0.f, health - amount);
        flash = .15f;
        if (health <= 0)
        {
            world.society.RewardMonsterKill(world, citizen, boss);
            world.combat.Defeat(world, *this, false);
            world.Scene().Destroy(Id());
        }
    }
}
