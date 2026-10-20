#include "stdafx.h"
#include "Prototype.h"
#include "PrototypeWorld.h"
#include "EchoActor.h"
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <queue>
#include <sstream>

// Opt-in checks. No window, save directory, or save writes are created.
int RunLevelOneChecks()
{
    using namespace prototype;
    int failures = 0;
    auto check = [&failures](bool value, const char* name)
    {
        std::cout << (value ? "PASS: " : "FAIL: ") << name << '\n';
        if (!value)
            ++failures;
    };
    auto point = [](int index)
    {
        Position p = Place(0,
                           0,
                           float(index % RegionGridSize + RegionGridOrigin) + .5f,
                           float(index / RegionGridSize + RegionGridOrigin) + .5f);
        p.Normalize();
        return p;
    };
    bool connected = true;
    bool outskirtsSpawned = true;
    for (int seed = 0; seed < 32; ++seed)
    {
        PrototypeWorld world;
        world.combat.seed = static_cast<std::uint64_t>(seed);
        world.Stream();
        std::array<bool, RegionGridSize * RegionGridSize> visited{};
        std::queue<int> frontier;
        constexpr int start =
            (RoadUpper - RegionGridOrigin) * RegionGridSize + RoadUpper - RegionGridOrigin;
        frontier.push(start);
        visited[start] = true;
        const int offsets[] = {-1, 1, -RegionGridSize, RegionGridSize};
        while (!frontier.empty())
        {
            const int current = frontier.front();
            frontier.pop();
            for (int offset : offsets)
            {
                const int next = current + offset;
                if (next < 0 || next >= RegionGridSize * RegionGridSize ||
                    (offset == -1 && current % RegionGridSize == 0) ||
                    (offset == 1 && current % RegionGridSize == RegionGridSize - 1) ||
                    visited[next])
                    continue;
                if (world.CanOccupy(point(next)))
                {
                    visited[next] = true;
                    frontier.push(next);
                }
            }
        }
        for (int i = 0; i < RegionGridSize * RegionGridSize; ++i)
            connected = connected && (!world.CanOccupy(point(i)) || visited[i]);
        connected = connected && world.CanOccupy(LevelOne::Altar()) &&
                    world.CanOccupy(world.Player().position);
        world.combat.Update(world, .01f);
        outskirtsSpawned = outskirtsSpawned && !world.combat.enemies.empty();
        for (const auto& enemy : world.combat.enemies)
            outskirtsSpawned =
                outskirtsSpawned && SettlementWorld::TownAt(enemy.WorldPosition()) < 0 &&
                world.CanOccupy(enemy.WorldPosition()) && world.Scene().Visible(enemy.Id());
    }
    check(connected, "32 seeds: every walkable level-one tile connects to camp and altar");
    check(outskirtsSpawned,
          "32 seeds: starting inside a large safe village still populates its loaded outskirts");

    {
        PrototypeWorld encounters;
        encounters.combat.seed = 2026;
        bool everyTown = true;
        for (int town = 0; town < SettlementWorld::TownCount; ++town)
        {
            encounters.Player().SetWorldPosition(SettlementWorld::Center(town));
            encounters.Stream();
            const auto before = encounters.combat.enemies.size();
            encounters.combat.Update(encounters, 3.f);
            everyTown = everyTown && encounters.combat.enemies.size() == before + 1;
        }
        check(everyTown, "all seven villages can spawn enemies outside their own boundaries");

        encounters.combat.enemies.clear();
        std::array<ActorId, 10> regularIds{};
        for (std::size_t i = 0; i < regularIds.size(); ++i)
        {
            auto& enemy = encounters.Scene().Create<EnemyActor>(0);
            auto position = LevelOne::Altar();
            position.y += float(i);
            position.Normalize();
            enemy.SetWorldPosition(position);
            enemy.strike = position;
            enemy.health = 12;
            regularIds[i] = enemy.Id();
        }
        auto& boss = encounters.Scene().Create<EnemyActor>(0);
        boss.SetWorldPosition(LevelOne::Altar());
        boss.strike = boss.WorldPosition();
        boss.boss = true;
        boss.health = 123;
        boss.maximumHealth = 620;
        encounters.combat.kills = 12;
        encounters.combat.bossActive = true;
        const auto bossPosition = boss.WorldPosition();
        encounters.Player().SetWorldPosition(SettlementWorld::Center(1));
        encounters.Stream();
        encounters.combat.Update(encounters, 6.f);
        int nearby = 0;
        bool preserved = true;
        for (const auto id : regularIds)
        {
            const auto enemy = static_cast<const EnemyActor*>(encounters.Scene().Find(id));
            preserved = preserved && enemy && enemy->health == 12;
            if (enemy && Distance(enemy->WorldPosition(), encounters.Player().WorldPosition()) < 60)
            {
                ++nearby;
                preserved = preserved && SettlementWorld::TownAt(enemy->WorldPosition()) < 0 &&
                            encounters.CanOccupy(enemy->WorldPosition());
            }
        }
        check(nearby == 1 && preserved && encounters.combat.enemies.size() == 11 &&
                  boss.health == 123 && Distance(boss.WorldPosition(), bossPosition) < .001f,
              "full regular pool reuses one dormant enemy near the new village, preserving IDs, "
              "health and boss progress");
        std::stringstream encounterSave;
        encounters.combat.Write(encounterSave);
        LevelOne restoredEncounters;
        check(restoredEncounters.Read(encounterSave) && restoredEncounters.enemies.size() == 11,
              "ten regular enemies plus the untouched boss remain compatible with saved combat");
        Position nearbyPosition;
        for (const auto& enemy : encounters.combat.enemies)
            if (!enemy.boss &&
                Distance(enemy.WorldPosition(), encounters.Player().WorldPosition()) < 60)
                nearbyPosition = enemy.WorldPosition();
        for (auto& enemy : encounters.combat.enemies)
            if (!enemy.boss)
                enemy.SetWorldPosition(nearbyPosition);
        const auto previousSequence = encounters.combat.sequence;
        encounters.combat.Update(encounters, 6.f);
        check(encounters.combat.sequence == previousSequence &&
                  encounters.combat.enemies.size() == 11,
              "a full nearby encounter pool is left in place instead of teleporting or growing");
    }

    PrototypeWorld world;
    world.combat.seed = 2026;
    world.Stream();
    world.combat.autoAttack = false;
    auto collect = [&world](DropKind kind, int amount)
    {
        LootActor drop;
        drop.position = world.Player().position;
        drop.kind = kind;
        drop.value = amount;
        world.Scene().Create<LootActor>(0, drop);
        world.Update(.01f, 0, 0, false, false);
    };
    const float initialInterval = world.combat.ShotInterval();
    collect(DropKind::Soul, 20);
    check(world.combat.level == 2 && world.combat.experience == 0 &&
              world.combat.MaximumHealth() == 112 && world.combat.Damage() == 16 &&
              world.combat.ShotInterval() < initialInterval,
          "soul pickup increases level and all growth stats");
    collect(DropKind::Weapon, 1);
    check(world.combat.weapon == 1 && world.combat.Damage() == 21, "weapon pickup improves damage");
    world.Player().health = 50;
    collect(DropKind::Healing, 30);
    check(world.Player().health == 80, "healing pickup restores health");
    world.Player().health = world.combat.MaximumHealth();
    collect(DropKind::Healing, 30);
    check(!world.combat.drops.empty(), "healing is not wasted at full health");
    collect(DropKind::Magnet, 10);
    check(world.combat.magnetTime > 9 && world.combat.PickupRange() == 12,
          "magnet expands attraction range");

    world.Player().position = LevelOne::Altar();
    world.Player().position.x -= 1;
    world.combat.enemies.clear();
    world.combat.autoAttack = true;
    EnemyActor target;
    target.position = LevelOne::Altar();
    target.position.x += 2;
    target.strike = target.position;
    world.Scene().Create<EnemyActor>(0, target);
    world.Update(.01f, 0, 0, false, false);
    check(!world.combat.projectiles.empty(),
          "nearest visible enemy in range triggers automatic fire");
    check(!world.combat.projectiles.empty() && Distance(world.combat.projectiles[0].WorldPosition(),
                                                        world.Player().WorldPosition()) < .001f,
          "projectile created during player update waits until next frame");
    world.combat.autoAttack = false;
    world.Update(.01f, 0, 0, false, false);
    check(!world.combat.projectiles.empty() && Distance(world.combat.projectiles[0].WorldPosition(),
                                                        world.Player().WorldPosition()) > .01f,
          "projectile moves through its own polymorphic update next frame");
    world.combat.autoAttack = true;
    world.combat.projectiles.clear();
    world.combat.shotCooldown = 0;
    auto& wall = world.Scene().Create<SceneryActor>(0);
    wall.kind = SceneryKind::Rock;
    wall.position = LevelOne::Altar();
    wall.position.x += 1;
    const auto wallId = wall.Id();
    world.RefreshCollision();
    check(world.Blocked(wall.WorldPosition()), "graph-owned obstacle participates in collision");
    wall.enabled = false;
    world.RefreshCollision();
    check(!world.Blocked(wall.WorldPosition()), "disabled obstacle is removed from collision");
    wall.enabled = true;
    world.RefreshCollision();
    world.Update(.01f, 0, 0, false, false);
    check(world.combat.projectiles.empty(), "solid obstacle prevents automatic targeting");
    world.Scene().Destroy(wallId);
    world.Scene().FlushDestroyed();
    world.RefreshCollision();
    world.combat.enemies[0].position = Place(2, 0, TownCenter, TownCenter);
    world.Update(.01f, 0, 0, false, false);
    check(world.combat.projectiles.empty(), "out-of-range enemy does not trigger fire");

    world.combat.kills = 12;
    world.combat.Interact(world);
    check(world.combat.bossActive, "12 kills unlock the altar boss");
    world.combat.autoAttack = false;
    for (auto& enemy : world.combat.enemies)
    {
        if (!enemy.boss)
            continue;
        enemy.health = 1;
        ProjectileActor shot;
        shot.position = enemy.position;
        shot.remaining = 1;
        shot.damage = 10;
        world.Scene().Create<ProjectileActor>(0, shot);
    }
    world.Update(.01f, 0, 0, false, false);
    check(world.combat.bossDefeated && !world.combat.bossActive,
          "boss defeat records completion and rewards");
    std::stringstream save;
    save << std::setprecision(17);
    world.combat.Write(save);
    LevelOne restored;
    check(restored.Read(save) && restored.seed == world.combat.seed && restored.level == 2 &&
              restored.weapon == 1 && restored.bossDefeated &&
              restored.drops.size() == world.combat.drops.size(),
          "combat state round trip preserves growth, enemies and loot");
    std::stringstream damaged("LEVEL_ONE_1 invalid");
    check(!restored.Read(damaged), "invalid combat data is rejected");
    std::istringstream legacyCombatInput("LEVEL_ONE_1\n2026 0 1 0 0 0 0 0 0 1 0 0 0\n"
                                         "1\n1 0 3.5 4.5 1 0 3.5 4.5 0 32 32 1 0\n0\n");
    LevelOne legacyCombat;
    check(legacyCombat.Read(legacyCombatInput) && legacyCombat.enemies.size() == 1 &&
              legacyCombat.enemies[0].health == 32 &&
              SettlementWorld::TownAt(legacyCombat.enemies[0].WorldPosition()) < 0,
          "legacy enemies retain their state and relocate outside enlarged safe villages");
    world.Die();
    world.Die();
    check(world.echoes.size() == 1 && world.combat.level == 1 && world.combat.weapon == 0 &&
              world.combat.experience == 0 && world.combat.magnetTime == 0 &&
              world.combat.Damage() == 12 && world.combat.ShotInterval() == initialInterval &&
              world.combat.AttackRange() == 5.5f && world.combat.PickupRange() == 2.4f &&
              world.combat.bossDefeated && world.Player().health == 100 &&
              world.combat.MaximumHealth() == 100,
          "one death resets personal growth and buffs while preserving world completion");
    world.Stream();
    const auto& souls = world.Scene().OfType(std::type_index(typeid(EchoActor)));
    check(souls.size() == 1 &&
              world.society.citizens.size() == SettlementWorld::InitialCitizenCount + 1,
          "one death creates one grave soul and one distinct citizen; stream does not duplicate "
          "souls");
    world.Update(.1f, 0, 0, false, false);
    if (!souls.empty())
    {
        const auto& soul = static_cast<const EchoActor&>(*souls.begin()->second);
        const float distance = Distance(soul.WorldPosition(), world.echoes[0].birth);
        check(soul.kind == SceneryKind::Soul && distance > .1f && distance <= 1.01f,
              "soul continues orbiting its own grave during respawn");
    }
    PrototypeWorld mobility;
    mobility.combat.autoAttack = false;
    mobility.Stream();
    ActorUpdateContext movement;
    movement.world = &mobility;
    movement.dt = .05f;
    movement.screenX = movement.screenY = 1;
    const auto startWalking = mobility.Player().WorldPosition();
    mobility.Player().Update(movement);
    const float walked = Distance(startWalking, mobility.Player().WorldPosition());
    mobility.Player().SetWorldPosition(startWalking);
    movement.running = true;
    mobility.Player().Update(movement);
    check(Distance(startWalking, mobility.Player().WorldPosition()) > walked * 1.5f,
          "running input increases movement speed independently of dash");
    mobility.Player().SetWorldPosition(startWalking);
    check(mobility.Player().Dash(mobility, 0, 0) && !mobility.Player().Dash(mobility, 1, 0),
          "dash remembers the last movement direction and rejects cooldown retriggers");
    movement.running = false;
    movement.screenX = movement.screenY = 0;
    movement.dt = .03f;
    for (int frame = 0; frame < 6; ++frame)
        mobility.Player().Update(movement);
    check(std::abs(Distance(startWalking, mobility.Player().WorldPosition()) - 3.f) < .01f &&
              !mobility.Player().IsDashing(),
          "dash travels the same three-tile distance without continued movement input");
    mobility.Player().SetWorldPosition(startWalking);
    mobility.Player().ResetMovement();
    auto& dashWall = mobility.Scene().Create<SceneryActor>(0);
    dashWall.kind = SceneryKind::Rock;
    dashWall.position = startWalking;
    dashWall.position.x += 1;
    mobility.RefreshCollision();
    mobility.Player().Dash(mobility, 1, 1);
    movement.dt = .18f;
    mobility.Player().Update(movement);
    check(mobility.Player().WorldPosition().x < startWalking.x + .5f &&
              !mobility.Player().IsDashing(),
          "high-speed dash stops before a solid tile instead of tunnelling");
    mobility.Die();
    check(mobility.Player().DashCooldown() == 0 && !mobility.Player().IsDashing(),
          "respawn clears transient dash state");
    std::cout << "Failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
