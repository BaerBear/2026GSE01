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
          "monsters patrol while the player remains safely in town");
    check(SettlementWorld::TownAt(enemy.WorldPosition()) < 0,
          "patrol paths do not enter village safety zones");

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
    check(enemy.targetKind == EnemyTarget::None, "entering town drops a pursued NPC target");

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
