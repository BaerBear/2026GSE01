#include "SettlementWorld.h"
#include "PrototypeWorld.h"
#include "BehaviorPolicy.h"
#include "PerformanceLog.h"
#include <algorithm>
#include <cmath>
#include <utility>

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

    void SettlementWorld::ReportTownMonster(
        PrototypeWorld& world, int town, std::uint64_t enemy, int witness, bool central)
    {
        auto& alert = townAlerts[town];
        if (alert.enemy && alert.expires > world.clock && alert.enemy != enemy &&
            (alert.central || !central))
            return;
        if (alert.enemy != enemy || (central && !alert.central))
        {
            alert = {};
            alert.enemy = enemy;
            alert.central = central;
            PerformanceLog::Get().Event("town_monster_alert town=" + std::to_string(town) +
                                        " enemy=" + std::to_string(enemy) +
                                        " witness=" + std::to_string(witness) +
                                        " central=" + std::to_string(central));
            if (TownAt(world.Player().WorldPosition()) == town)
                world.notice = central ? L"마을 중심부에 몬스터가 접근했습니다."
                                       : L"주민이 몬스터를 발견해 경비를 불렀습니다.";
        }
        alert.expires = world.clock + 3;
    }

    void SettlementWorld::UpdateTownDefense(PrototypeWorld& world, float dt)
    {
        townDefenseTimer -= dt;
        if (townDefenseTimer > 0)
            return;
        townDefenseTimer = .45f;
        for (auto& citizen : citizens)
            citizen.defenseEnemy = 0;
        for (int town = 0; town < TownCount; ++town)
        {
            auto& alert = townAlerts[town];
            const auto* enemy = dynamic_cast<const EnemyActor*>(world.Scene().Find(alert.enemy));
            if (alert.expires <= world.clock || !enemy || enemy->health <= 0 ||
                TownAt(enemy->WorldPosition()) != town)
                alert = {};
            else if (alert.central && Distance(enemy->WorldPosition(), Center(town)) > 12)
                alert.central = false;
        }
        for (const auto& enemy : world.combat.enemies)
        {
            if (enemy.health <= 0)
                continue;
            const auto position = enemy.WorldPosition();
            const int town = TownAt(position);
            if (town >= 0 && Distance(position, Center(town)) <= 12)
                ReportTownMonster(world, town, enemy.Id(), -1, true);
        }
        for (int town = 0; town < TownCount; ++town)
        {
            auto& alert = townAlerts[town];
            if (!alert.enemy)
                continue;
            const auto position = world.Scene().WorldPosition(alert.enemy);
            std::vector<std::pair<float, int>> candidates;
            for (std::size_t i = 0; i < citizens.size(); ++i)
            {
                const auto& citizen = citizens[i];
                if (citizen.health <= citizen.maximumHealth * .4f || citizen.recovering ||
                    citizen.hunger > 65 || CombatSkill(citizen.profession) < .7f ||
                    citizen.activity == Activity::Migrate ||
                    citizen.activity == Activity::DeliverMail)
                    continue;
                const float distance = Distance(citizen.position, position);
                if (distance <= (alert.central ? 27.f : 18.f) && TownAt(citizen.position) == town)
                    candidates.emplace_back(
                        distance - (citizen.profession == Profession::Guard ? 4 : 0), int(i));
            }
            std::sort(candidates.begin(), candidates.end());
            for (std::size_t i = 0; i < (std::min)(candidates.size(), std::size_t{4}); ++i)
                citizens[candidates[i].second].defenseEnemy = alert.enemy;
        }
    }

    bool SettlementWorld::UpdateThreat(PrototypeWorld& world, std::size_t index, float dt)
    {
        auto& c = citizens[index];
        const float skill = CombatSkill(c.profession);
        const auto assigned = c.defenseEnemy;
        c.threatTimer -= dt;
        if (c.threatTimer <= 0)
        {
            c.monsterThreat = 0;
            float nearest = 8;
            for (const auto& enemy : world.combat.enemies)
            {
                const float distance = Distance(c.position, enemy.WorldPosition());
                if (enemy.health > 0 && world.Scene().Enabled(enemy.Id()) && distance <= nearest &&
                    CanSee(c.position, enemy.WorldPosition()))
                {
                    nearest = distance;
                    c.monsterThreat = enemy.Id();
                }
            }
            if (c.monsterThreat && skill < .7f)
            {
                const int town = TownAt(c.position);
                if (town >= 0 && TownAt(world.Scene().WorldPosition(c.monsterThreat)) == town)
                    ReportTownMonster(world, town, c.monsterThreat, int(index), false);
            }
            if (!c.monsterThreat)
                c.monsterThreat = assigned;
            c.threatTimer = .32f + float(index % 7) * .012f;
        }
        auto monster = dynamic_cast<EnemyActor*>(world.Scene().Find(c.monsterThreat));
        if (monster &&
            (monster->health <= 0 || !world.Scene().Enabled(monster->Id()) ||
             (monster->Id() != assigned && Distance(c.position, monster->WorldPosition()) > 10)))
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
        input.combatSkill = skill;
        input.opponentStrength =
            monster ? (monster->boss ? 2.f : monster->maximumHealth / 72.f) : 1.f;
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
        const bool flee =
            (monster && (c.recovering || skill < .7f || decision.flee >= decision.fight)) ||
            (human && c.recovering);
        if (flee)
        {
            if (c.activity != Activity::Flee || c.decision <= 0)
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
                c.decision = .25f;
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
                    c.attackMotion.Begin(
                        AttackKind::Melee, world.clock, c.position, monster->WorldPosition(), .55f);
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
                    const int goal = NavigationCell(monster->WorldPosition());
                    if (goal >= 0 && goal != NavigationCell(c.destination))
                    {
                        c.route.clear();
                        c.waypoint = 0;
                    }
                    if (goal >= 0)
                        c.destination = NavigationPosition(goal);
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
        if (c.health <= 0)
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
