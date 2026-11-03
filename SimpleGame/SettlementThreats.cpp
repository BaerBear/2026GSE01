#include "SettlementWorld.h"
#include "PrototypeWorld.h"
#include "BehaviorPolicy.h"
#include "PerformanceLog.h"
#include <algorithm>
#include <cmath>

namespace prototype
{
    namespace
    {
        float CombatSkill(Profession job)
        {
            switch (job)
            {
            case Profession::Guard:
                return 1;
            case Profession::Hunter:
                return .8f;
            case Profession::Raider:
                return .7f;
            case Profession::Keeper:
                return .5f;
            case Profession::Merchant:
                return .2f;
            case Profession::Scholar:
                return .1f;
            }
            return .2f;
        }
    }

    bool SettlementWorld::UpdateThreat(PrototypeWorld& world, std::size_t index, float dt)
    {
        auto& c = citizens[index];
        c.threatTimer -= dt;
        if (c.threatTimer <= 0)
        {
            c.monsterThreat = 0;
            float nearest = 8;
            if (TownAt(c.position) < 0)
                for (const auto& enemy : world.combat.enemies)
                {
                    const float distance = Distance(c.position, enemy.WorldPosition());
                    if (enemy.health > 0 && world.Scene().Enabled(enemy.Id()) &&
                        distance <= nearest && CanSee(c.position, enemy.WorldPosition()))
                    {
                        nearest = distance;
                        c.monsterThreat = enemy.Id();
                    }
                }
            c.threatTimer = .35f;
        }
        auto monster = dynamic_cast<EnemyActor*>(world.Scene().Find(c.monsterThreat));
        if (monster &&
            (monster->health <= 0 || !world.Scene().Enabled(monster->Id()) ||
             Distance(c.position, monster->WorldPosition()) > 10 || TownAt(c.position) >= 0))
        {
            monster = nullptr;
            c.monsterThreat = 0;
        }
        Position threat;
        bool human = false;
        if (c.aggressor >= 0 && c.aggressor < int(citizens.size()) &&
            citizens[c.aggressor].health > 0)
        {
            threat = citizens[c.aggressor].position;
            human = Distance(c.position, threat) < 8;
        }
        else if (c.aggressor == -2 && world.Player().health > 0 && world.deathEffect <= 0)
        {
            threat = world.Player().WorldPosition();
            human = Distance(c.position, threat) < 8;
        }
        if (!human)
            c.aggressor = -1;
        int threats = human ? 1 : 0;
        if (monster)
        {
            threat = monster->WorldPosition();
            for (const auto& other : world.combat.enemies)
                if (other.health > 0 && world.Scene().Enabled(other.Id()) &&
                    Distance(c.position, other.WorldPosition()) < 7 &&
                    CanSee(c.position, other.WorldPosition()))
                    ++threats;
        }
        SurvivalInput input;
        input.health = c.health / c.maximumHealth;
        input.hunger = c.hunger / 100;
        input.aggression = c.weights[1];
        input.combatSkill = CombatSkill(c.profession);
        input.opponentStrength = monster ? (monster->boss ? 2.f : .45f) : 1;
        input.nearbyThreats = threats;
        input.recovering = c.recovering;
        const auto decision = EvaluateSurvival(input);
        if (decision.recover != c.recovering)
            PerformanceLog::Get().Event("citizen_survival id=" + std::to_string(index) +
                                        " recovering=" + std::to_string(decision.recover) +
                                        " hp=" + std::to_string(input.health) +
                                        " rest=" + std::to_string(decision.rest));
        c.recovering = decision.recover;
        c.restUtility = decision.rest;
        c.fightUtility = decision.fight;
        c.fleeUtility = decision.flee;
        const bool flee = (monster && (c.recovering || decision.flee >= decision.fight)) ||
                          (human && c.recovering);
        if (flee)
        {
            if (c.activity != Activity::Flee || c.decision <= 0 ||
                (c.route.empty() && c.repath <= 0) || Distance(c.position, c.destination) < .4f)
            {
                Position best = HomeDoor(c);
                float score = -1e9f;
                const auto consider = [&](Position candidate)
                {
                    candidate.Normalize();
                    const int cell = NavigationCell(candidate);
                    if (cell < 0)
                        return;
                    candidate = NavigationPosition(cell);
                    if (!CanStand(candidate) || Distance(candidate, c.position) < .5f ||
                        !CanSee(c.position, candidate))
                        return;
                    const float awayX =
                        float(c.position.cx - threat.cx) * ChunkSize + c.position.x - threat.x;
                    const float awayY =
                        float(c.position.cy - threat.cy) * ChunkSize + c.position.y - threat.y;
                    const float stepX = float(candidate.cx - c.position.cx) * ChunkSize +
                                        candidate.x - c.position.x;
                    const float stepY = float(candidate.cy - c.position.cy) * ChunkSize +
                                        candidate.y - c.position.y;
                    if (awayX * stepX + awayY * stepY < 0)
                        return;
                    const float value = (std::min)(20.f, Distance(candidate, threat)) -
                                        Distance(candidate, c.position) * .25f +
                                        (monster && TownAt(candidate) >= 0 ? 20.f : 0.f) -
                                        Distance(candidate, HomeDoor(c)) * .03f;
                    if (value > score)
                    {
                        score = value;
                        best = candidate;
                    }
                };
                consider(HomeDoor(c));
                consider(Center(c.home));
                for (int town = 0; town < TownCount; ++town)
                    consider(Center(town));
                for (int direction = 0; direction < 16; ++direction)
                {
                    const float angle = direction * 6.2831853f / 16;
                    auto candidate = c.position;
                    candidate.x += std::cos(angle) * 7;
                    candidate.y += std::sin(angle) * 7;
                    consider(candidate);
                }
                CancelJourney(world, index);
                SetActivity(c, Activity::Flee, best);
                c.decision = .8f;
            }
            c.decision -= dt;
            const auto before = c.position;
            Move(c, dt * 1.4f);
            if (Distance(before, threat) < 2.5f &&
                Distance(c.position, threat) + .001f < Distance(before, threat))
            {
                c.position = before;
                c.route.clear();
                c.waypoint = 0;
                c.decision = 0;
            }
            return true;
        }
        if (monster)
        {
            if (c.activity != Activity::FightMonster)
            {
                CancelJourney(world, index);
                SetActivity(c, Activity::FightMonster, monster->WorldPosition());
            }
            if (Distance(c.position, monster->WorldPosition()) < 1.3f &&
                CanSee(c.position, monster->WorldPosition()))
            {
                if (c.attack <= 0)
                {
                    c.attack = 1.4f;
                    const float damage = c.profession == Profession::Guard    ? 14.f
                                         : c.profession == Profession::Hunter ? 12.f
                                         : c.profession == Profession::Raider ? 11.f
                                                                              : 6.f;
                    monster->TakeDamageFromNpc(world, damage, index);
                }
            }
            else
            {
                if (c.decision <= 0 || Distance(c.destination, monster->WorldPosition()) > 1)
                {
                    c.destination = monster->WorldPosition();
                    c.route.clear();
                    c.waypoint = 0;
                    c.decision = .7f;
                }
                c.decision -= dt;
                Move(c, dt);
            }
            return true;
        }
        if (c.activity == Activity::Flee || c.activity == Activity::FightMonster)
            SetActivity(c, Activity::Rest, HomeDoor(c));
        if (c.recovering && c.activity != Activity::Rest)
        {
            CancelJourney(world, index);
            SetActivity(c, Activity::Rest, HomeDoor(c));
        }
        return false;
    }

    void SettlementWorld::MonsterDamage(PrototypeWorld& world,
                                        std::size_t victim,
                                        float amount,
                                        std::uint64_t monster)
    {
        if (victim >= citizens.size() || amount <= 0 || !std::isfinite(amount))
            return;
        auto& c = citizens[victim];
        if (c.health <= 0 || TownAt(c.position) >= 0)
            return;
        c.health = (std::max)(0.f, c.health - amount);
        c.monsterThreat = monster;
        c.threatTimer = 0;
        Record(world, SocietyEvent::MonsterAttack, -1, int(victim), int(amount), c.home);
        PerformanceLog::Get().Event("monster_hit citizen=" + std::to_string(victim) +
                                    " monster=" + std::to_string(monster) +
                                    " health=" + std::to_string(c.health));
        if (c.health <= 0)
        {
            CancelJourney(world, victim);
            SetActivity(c, Activity::Dead, c.position);
            c.monsterThreat = 0;
            Record(world, SocietyEvent::MonsterDeath, -1, int(victim), 0, c.home);
            if (speaker == int(victim))
                world.CloseDialogue();
        }
    }

    void SettlementWorld::RewardMonsterKill(PrototypeWorld& world, std::size_t citizen, bool boss)
    {
        if (citizen >= citizens.size() || citizens[citizen].health <= 0)
            return;
        auto& c = citizens[citizen];
        c.goods = (std::min)(999, c.goods + (boss ? 6 : 2));
        c.maximumHealth = (std::min)(160.f, c.maximumHealth + .3f);
        c.insight = (std::min)(100.f, c.insight + .5f);
        Record(world, SocietyEvent::MonsterSlain, int(citizen), -1, boss ? 6 : 2, c.home);
    }
}
