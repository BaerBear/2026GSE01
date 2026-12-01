#include "Prototype.h"
#include "PrototypeWorld.h"
#include "BehaviorPolicy.h"
#include "WorldSnapshot.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <sstream>

// Opt-in CPU simulation checks. No window, GPU initialization, or persistent save writes.
int RunAgentAiChecks()
{
    using namespace prototype;
    int failures = 0;
    const auto check = [&](bool value, const char* name)
    {
        std::cout << (value ? "PASS: " : "FAIL: ") << name << '\n';
        failures += !value;
    };
    const auto point = [](float x, float y)
    {
        auto p = Place(0, 0, x, y);
        p.Normalize();
        return p;
    };
    const auto tick = [](PrototypeWorld& world, EnemyActor& enemy)
    {
        world.clock += .05;
        world.society.BeginTick(world, .05f);
        ActorUpdateContext context;
        context.world = &world;
        context.dt = .05f;
        context.playerActive = false;
        enemy.Update(context);
    };
    SurvivalInput healthy;
    healthy.combatSkill = 1;
    healthy.opponentStrength = .45f;
    healthy.nearbyThreats = 1;
    auto policy = EvaluateSurvival(healthy);
    check(policy.fight > policy.flee && !policy.recover, "healthy trained guard chooses combat");
    auto merchant = healthy;
    merchant.combatSkill = .2f;
    policy = EvaluateSurvival(merchant);
    check(policy.flee > policy.fight, "healthy untrained merchant may flee instead of fighting");
    auto wounded = healthy;
    wounded.health = .2f;
    policy = EvaluateSurvival(wounded);
    check(policy.recover && policy.flee > policy.fight,
          "critically wounded guard values survival over combat");
    wounded.health = .8f;
    wounded.recovering = true;
    check(EvaluateSurvival(wounded).recover, "recovery hysteresis prevents early return to combat");
    wounded.health = .95f;
    check(!EvaluateSurvival(wounded).recover, "recovery releases after sufficient health and food");

    PrototypeWorld world;
    world.combat.seed = 2026;
    world.combat.autoAttack = false;
    world.Stream();
    auto& enemy = world.Scene().Create<EnemyActor>(0);
    enemy.SetWorldPosition(point(56.5f, 7.5f));
    enemy.ResetBrain(enemy.WorldPosition());
    const auto origin = enemy.WorldPosition();
    float maximumMovement = 0;
    for (int i = 0; i < 160; ++i)
    {
        tick(world, enemy);
        maximumMovement = (std::max)(maximumMovement, Distance(origin, enemy.WorldPosition()));
    }
    check(SettlementWorld::TownAt(world.Player().WorldPosition()) == 0 && maximumMovement > .3f,
          "monsters patrol while the player remains in town");

    enemy.SetWorldPosition(origin);
    enemy.ResetBrain(origin);
    world.Player().SetWorldPosition(point(72.5f, 7.5f));
    tick(world, enemy);
    check(enemy.targetKind == EnemyTarget::None,
          "outside player is not chased beyond detection range");
    world.Player().SetWorldPosition(point(61.5f, 7.5f));
    enemy.perception = 0;
    tick(world, enemy);
    check(enemy.targetKind == EnemyTarget::Player, "visible nearby player can be acquired");
    auto& resident = world.society.citizens[1];
    resident.position = point(58.5f, 7.5f);
    enemy.perception = 0;
    tick(world, enemy);
    check(enemy.targetKind == EnemyTarget::Citizen && enemy.targetCitizen == 1,
          "a substantially closer NPC replaces a player target");
    std::stringstream combatSave;
    world.combat.Write(combatSave);
    LevelOne loadedCombat;
    check(loadedCombat.Read(combatSave) && loadedCombat.enemies.size() == 1 &&
              loadedCombat.enemies[0].targetKind == EnemyTarget::Citizen &&
              loadedCombat.enemies[0].targetCitizen == 1 &&
              Distance(loadedCombat.enemies[0].home, enemy.home) < .001f,
          "monster patrol anchors and stable citizen targets survive combat save reload");

    const float playerHp = world.Player().health;
    const int crime = world.society.playerCrime;
    enemy.targetKind = EnemyTarget::Citizen;
    enemy.targetCitizen = 1;
    enemy.strike = resident.position;
    enemy.warning = .01f;
    tick(world, enemy);
    check(resident.health == 91 && world.Player().health == playerHp &&
              world.society.playerCrime == crime,
          "NPC-targeted telegraph damages the NPC, not the player or player reputation");
    resident.position = SettlementWorld::Center(0);
    enemy.warning = 0;
    enemy.perception = 0;
    world.Player().SetWorldPosition(SettlementWorld::Center(0));
    tick(world, enemy);
    check(enemy.targetKind == EnemyTarget::None,
          "leaving detection range drops the pursued target");

    enemy.SetWorldPosition(origin);
    enemy.ResetBrain(origin);
    resident.position = point(58.5f, 7.5f);
    resident.destination = resident.position;
    resident.profession = Profession::Merchant;
    resident.health = resident.maximumHealth;
    resident.threatTimer = 0;
    world.society.BeginTick(world, .05f);
    const float beforeFlee = Distance(resident.position, enemy.WorldPosition());
    world.society.UpdateCitizen(world, 1, .05f);
    check(resident.activity == Activity::Flee &&
              Distance(resident.position, enemy.WorldPosition()) >= beforeFlee,
          "merchant flees without taking a first step toward the close threat");
    resident.health = 20;
    resident.profession = Profession::Guard;
    resident.threatTimer = 0;
    world.society.UpdateCitizen(world, 1, .05f);
    check(resident.recovering && resident.activity == Activity::Flee,
          "a wounded guard retreats even if previously committed to combat");
    resident.position = world.society.HomeDoor(resident);
    resident.threatTimer = 0;
    world.society.BeginTick(world, .05f);
    world.society.UpdateCitizen(world, 1, .05f);
    check(resident.activity == Activity::Rest && resident.health > 20,
          "an injured survivor recovers at its own home after escaping danger");

    enemy.SetWorldPosition(origin);
    enemy.ResetBrain(origin);
    resident.position = point(57.5f, 7.5f);
    resident.health = resident.maximumHealth;
    resident.recovering = false;
    resident.activity = Activity::Patrol;
    resident.threatTimer = 0;
    const int oldKills = world.combat.kills, oldExperience = world.combat.experience;
    const int oldGoods = resident.goods;
    for (int i = 0; i < 100 && enemy.health > 0; ++i)
    {
        world.clock += .05;
        world.society.BeginTick(world, .05f);
        world.society.UpdateCitizen(world, 1, .05f);
    }
    check(enemy.health == 0 && resident.goods >= oldGoods + 2 && world.combat.kills == oldKills &&
              world.combat.experience == oldExperience,
          "NPC combat awards the NPC without granting player kills or experience");
    world.Scene().FlushDestroyed();
    world.society.MonsterDamage(world, 1, 500, 123);
    check(resident.health == 0 && resident.activity == Activity::Dead &&
              world.society.history.back().kind == SocietyEvent::MonsterDeath &&
              world.society.playerCrime == crime,
          "monster-caused NPC death preserves a separate truthful incident category");
    const auto json = BuildWorldSnapshot(world, 1, 0);
    check(json.find("\\ubaac\\uc2a4\\ud130") != std::string::npos &&
              json.find("\"recovering\":") != std::string::npos,
          "monitor includes monster incidents and NPC survival decisions");

    {
        PrototypeWorld invasion;
        invasion.combat.seed = 2026;
        invasion.Stream();
        for (auto& c : invasion.society.citizens)
            c.position = point(75.5f, 70.5f);
        auto& invader = invasion.Scene().Create<EnemyActor>(0);
        invader.SetWorldPosition(point(41.5f, 8.5f));
        invader.ResetBrain(invader.WorldPosition());
        invader.cooldown = 5;
        invasion.Player().SetWorldPosition(point(37.5f, 8.5f));
        for (int i = 0; i < 22; ++i)
            tick(invasion, invader);
        check(SettlementWorld::TownAt(invader.WorldPosition()) == 0 &&
                  invader.targetKind == EnemyTarget::Player,
              "monster follows visible prey through the village boundary");

        invader.SetWorldPosition(point(36.5f, 8.5f));
        auto& witness = invasion.society.citizens[3];
        witness.position = point(34.5f, 8.5f);
        witness.profession = Profession::Merchant;
        auto& guard = invasion.society.citizens[6];
        guard.position = point(22.5f, 8.5f);
        invasion.society.UpdateCitizen(invasion, 3, .05f);
        check(witness.activity == Activity::Flee &&
                  invasion.society.TownAlertEnemy(0) == invader.Id(),
              "untrained witness reports an outskirts incursion and flees");
        invasion.clock += .5;
        invasion.society.BeginTick(invasion, .5f);
        invasion.society.UpdateCitizen(invasion, 6, .05f);
        check(guard.activity == Activity::FightMonster && guard.defenseEnemy == invader.Id(),
              "reported threat dispatches a guard beyond individual detection range");
        invader.SetWorldPosition(SettlementWorld::Center(1));
        invasion.clock += .5;
        invasion.society.BeginTick(invasion, .5f);
        check(invasion.society.TownAlertEnemy(1) == invader.Id(),
              "an intruder in a village center alerts defenders without a witness");

        invader.species = EnemySpecies::AshGoat;
        invader.health = invader.maximumHealth = invader.Profile().maximumHealth;
        invader.SetWorldPosition(point(4.5f, 8.5f));
        invader.ResetBrain(invader.WorldPosition());
        invasion.Player().SetWorldPosition(SettlementWorld::Center(0));
        invader.targetKind = EnemyTarget::Player;
        invader.strike = invasion.Player().WorldPosition();
        invader.warning = .01f;
        tick(invasion, invader);
        check(invasion.combat.projectiles.size() == 1 &&
                  invasion.combat.projectiles[0].enemySource == invader.Id(),
              "ranged enemy launches a hostile projectile after its warning");
        const auto& cast = invader.attackMotion;
        const double release = cast.started + cast.timeToImpact;
        check(cast.kind == AttackKind::Ranged && cast.Active(invasion.clock) &&
                  release <= invasion.clock && invasion.clock - release < .05 && cast.aimX > 0,
              "a resumed ranged windup releases inside the projectile tick and plays recovery");
        ActorUpdateContext shotContext;
        shotContext.world = &invasion;
        shotContext.dt = .05f;
        if (!invasion.combat.projectiles.empty())
        {
            auto& shot = invasion.combat.projectiles[0];
            for (int i = 0; i < 18 && invasion.Scene().Enabled(shot.Id()); ++i)
                shot.Update(shotContext);
        }
        check(invasion.Player().health == 92,
              "hostile projectile can damage the player at the village camp");
    }
    {
        PrototypeWorld hunt;
        hunt.combat.seed = 2026;
        hunt.combat.autoAttack = false;
        hunt.Stream();
        for (auto& citizen : hunt.society.citizens)
            citizen.position = SettlementWorld::Center(1);
        auto& charger = hunt.Scene().Create<EnemyActor>(0);
        charger.species = EnemySpecies::Boar;
        charger.health = charger.maximumHealth = charger.Profile().maximumHealth;
        charger.SetWorldPosition(point(56.5f, 7.5f));
        charger.ResetBrain(charger.WorldPosition());
        charger.cooldown = 0;
        hunt.Player().SetWorldPosition(point(60.5f, 7.5f));
        tick(hunt, charger);
        const auto locked = charger.strike;
        check(charger.warning > 0 && Distance(locked, hunt.Player().WorldPosition()) < .01f,
              "charger locks its telegraphed destination before rushing");
        hunt.Player().SetWorldPosition(point(60.5f, 8.6f));
        for (int step = 0; step < 18; ++step)
            tick(hunt, charger);
        check(Distance(charger.WorldPosition(), locked) < .1f && hunt.Player().health == 100 &&
                  charger.recovery > 0 && charger.DamageMultiplier() == 1.5f,
              "sidestepping a locked charge exposes the attacker for counterplay");
        const auto stopped = charger.WorldPosition();
        const float before = charger.health;
        charger.TakeDamage(hunt, 10);
        tick(hunt, charger);
        check(charger.health == before - 15 && Distance(stopped, charger.WorldPosition()) < .001f,
              "an exposed enemy takes 1.5x damage and stays still during recovery");
        charger.recovery = 0;
        charger.rank = EnemyRank::Champion;
        charger.affix = EnemyAffix::Armored;
        check(charger.Profile().maximumHealth > 46 && charger.DamageMultiplier() == .65f,
              "armored champion has scaled health and reduces incoming damage");
        charger.recovery = .5f;
        check(charger.DamageMultiplier() == 1.5f,
              "recovery opens armored elites to full weakness damage");

        const auto& home = hunt.society.homes.front();
        const auto house = SettlementWorld::LotPosition(home.town, home.lot);
        auto start = house, beyond = house;
        start.x -= 1;
        beyond.x += 1;
        start.Normalize();
        beyond.Normalize();
        charger.SetWorldPosition(start);
        charger.ResetBrain(start);
        charger.targetKind = EnemyTarget::Player;
        hunt.Player().SetWorldPosition(beyond);
        charger.strike = beyond;
        charger.warning = charger.Profile().windup * .5f;
        for (int i = 0; i < 10; ++i)
            tick(hunt, charger);
        check(hunt.society.CanStand(charger.WorldPosition()) && charger.recovery > 0 &&
                  Distance(charger.WorldPosition(), beyond) > 1 && hunt.Player().health == 100,
              "a rush stops at a house without crossing it or damaging prey behind it");
    }
    std::stringstream societySave;
    resident.recovering = true;
    world.society.Write(societySave);
    SettlementWorld restored;
    check(restored.Read(societySave, 0) && restored.citizens[1].recovering &&
              restored.citizens[1].health == 0 && restored.citizens[1].activity == Activity::Dead,
          "new society save retains recovery intent and permanent deaths");
    std::cout
        << "Checks are CPU simulation only; they do not validate GPU output or live performance.\n";
    return failures ? 1 : 0;
}
