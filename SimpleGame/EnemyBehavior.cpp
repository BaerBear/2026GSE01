#include "EnemyActor.h"
#include "PrototypeWorld.h"
#include "PerformanceLog.h"
#include <algorithm>
#include <cmath>

namespace prototype
{
    float EnemyActor::DetectionRange() const
    {
        return Profile().detection;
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
        case EnemyBehavior::Recover:
            return "recover";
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
        recovery = 0;
        attackMotion = {};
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
        return SettlementWorld::InSociety(position);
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
                !SettlementWorld::InSociety(candidate) ||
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
                if (!world.society.CanStand(next))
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

    void EnemyActor::StartAttackMotion(double now)
    {
        const auto& stats = Profile();
        const float windup = (std::max)(stats.windup, warning);
        const auto kind = stats.projectileSpeed > 0 ? AttackKind::Ranged : AttackKind::Melee;
        attackMotion.Begin(
            kind, now - (windup - warning), WorldPosition(), strike, windup + .25f, windup);
    }

    void EnemyActor::Recover()
    {
        warning = 0;
        recovery = Profile().recovery;
        cooldown = Profile().cooldown;
        SetBehavior(EnemyBehavior::Recover);
    }

    void EnemyActor::Interrupt()
    {
        if (health > 0 && warning > 0)
            Recover();
    }

    bool EnemyActor::Charge(PrototypeWorld& world, float seconds)
    {
        float budget = Profile().chargeSpeed * seconds;
        while (budget > .0001f)
        {
            const auto origin = WorldPosition();
            const float distance = Distance(origin, strike);
            if (distance < .05f)
                break;
            const float step = (std::min)({distance, budget, .1f});
            auto next = origin;
            next.x +=
                (float(strike.cx - origin.cx) * ChunkSize + strike.x - origin.x) / distance * step;
            next.y +=
                (float(strike.cy - origin.cy) * ChunkSize + strike.y - origin.y) / distance * step;
            next.Normalize();
            if (!world.society.CanStand(next))
                return false;
            SetWorldPosition(next);
            budget -= step;
        }
        return true;
    }

    void EnemyActor::UpdateBrain(const ActorUpdateContext& context)
    {
        if (!context.world || health <= 0)
            return;
        auto& world = *context.world;
        const auto& stats = Profile();
        const float dt = context.dt;
        if (!brainReady)
            ResetBrain(WorldPosition());
        flash = (std::max)(0.f, flash - dt);
        markTime = (std::max)(0.f, markTime - dt);
        cooldown = (std::max)(0.f, cooldown - dt);
        memory = (std::max)(0.f, memory - dt);
        perception -= dt;
        recovery = (std::max)(0.f, recovery - dt);
        if (recovery > 0)
        {
            if (perception <= 0)
            {
                Perceive(world);
                perception = .35f;
            }
            SetBehavior(EnemyBehavior::Recover);
            return;
        }
        if (warning > 0)
        {
            // A loaded attack already has a saved telegraph but no transient motion.
            if (attackMotion.duration <= 0)
                StartAttackMotion(world.clock - dt);
            SetBehavior(EnemyBehavior::Windup);
            const float previousWarning = warning;
            warning = (std::max)(0.f, warning - dt);
            const float chargeTime = (std::min)(previousWarning, stats.windup * .5f) -
                                     (std::min)(warning, stats.windup * .5f);
            if (stats.chargeSpeed > 0 && chargeTime > 0 && !Charge(world, chargeTime))
            {
                Recover();
                return;
            }
            if (warning <= 0)
            {
                Position victim;
                if (stats.projectileSpeed > 0 && TargetPosition(world, victim))
                {
                    const auto origin = WorldPosition();
                    const float distance = Distance(origin, strike);
                    if (distance > .05f && distance <= stats.attackRange + 1 &&
                        world.society.CanSee(origin, strike))
                    {
                        const float angle = std::atan2(
                            float(strike.cy - origin.cy) * ChunkSize + strike.y - origin.y,
                            float(strike.cx - origin.cx) * ChunkSize + strike.x - origin.x);
                        for (int i = 0; i < stats.projectileCount; ++i)
                        {
                            const float spread = (i - (stats.projectileCount - 1) * .5f) * .2f;
                            auto& shot = world.Scene().Create<ProjectileActor>(0);
                            shot.SetWorldPosition(origin);
                            shot.dx = std::cos(angle + spread);
                            shot.dy = std::sin(angle + spread);
                            shot.damage = stats.damage;
                            shot.speed = stats.projectileSpeed;
                            shot.remaining = stats.attackRange + 1;
                            shot.enemySource = Id();
                            shot.targetCitizen = targetCitizen;
                        }
                    }
                }
                else if (TargetPosition(world, victim) &&
                         Distance(victim, strike) < stats.impactRadius &&
                         Distance(WorldPosition(), victim) <=
                             stats.attackRange + stats.impactRadius &&
                         world.society.CanSee(WorldPosition(), victim))
                {
                    if (targetKind == EnemyTarget::Player)
                    {
                        world.CloseDialogue();
                        world.combat.Hurt(world, stats.damage);
                    }
                    else
                        world.society.MonsterDamage(
                            world, std::size_t(targetCitizen), stats.damage, Id());
                }
                Recover();
            }
            return;
        }
        const float fromHome = Distance(WorldPosition(), home);
        const float leash = boss ? 22.f : 16.f;
        const bool raidIntoTown = !boss && targetKind != EnemyTarget::None && memory > 0 &&
                                  SettlementWorld::TownAt(lastSeen) >= 0;
        if (fromHome > (raidIntoTown ? 49.f : leash))
        {
            targetKind = EnemyTarget::None;
            targetCitizen = -1;
            SetBehavior(EnemyBehavior::Return);
        }
        if (behavior == EnemyBehavior::Return)
        {
            if (Distance(WorldPosition(), home) > 1)
            {
                Travel(world, home, stats.speed, dt);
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
            const auto origin = WorldPosition();
            const float distance = Distance(origin, victim);
            const bool ranged = stats.projectileSpeed > 0;
            const bool canAttack =
                distance <= stats.attackRange && world.society.CanSee(origin, victim);
            if (cooldown <= 0 && canAttack && (!ranged || distance > .05f))
            {
                strike = victim;
                warning = stats.windup;
                route.clear();
                waypoint = 0;
                repath = 0;
                StartAttackMotion(world.clock);
                SetBehavior(EnemyBehavior::Windup);
                return;
            }
            if (ranged && canAttack)
            {
                if (distance < 2.8f)
                {
                    auto retreat = origin;
                    if (distance <= .05f)
                        retreat.x += Id() % 2 ? 2.f : -2.f;
                    else
                    {
                        retreat.x -=
                            (float(victim.cx - origin.cx) * ChunkSize + victim.x - origin.x) /
                            distance * 2;
                        retreat.y -=
                            (float(victim.cy - origin.cy) * ChunkSize + victim.y - origin.y) /
                            distance * 2;
                    }
                    retreat.Normalize();
                    if (world.society.CanStand(retreat) && world.society.CanSee(origin, retreat))
                        Travel(world, retreat, stats.speed, dt);
                }
                return;
            }
            if (!canAttack)
                Travel(world, lastSeen, stats.speed, dt);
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
                if (world.society.CanStand(candidate))
                {
                    patrol = candidate;
                    repath = 0;
                    break;
                }
            }
            patrolWait = 1.5f;
        }
        Travel(world, patrol, stats.speed * .58f, dt);
    }

    void EnemyActor::TakeDamageFromNpc(PrototypeWorld& world, float amount, std::size_t citizen)
    {
        if (health <= 0 || !world.Scene().Enabled(Id()) || citizen >= world.society.citizens.size())
            return;
        health = (std::max)(0.f, health - amount * DamageMultiplier());
        flash = .15f;
        if (health <= 0)
        {
            world.society.RewardMonsterKill(world, citizen, boss);
            world.combat.Defeat(world, *this, false);
            world.Scene().Destroy(Id());
        }
    }
}
