#include "stdafx.h"
#include "Prototype.h"
#include "PrototypeWorld.h"
#include <array>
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
        Position p = Place(0, 0, float(index % 40 - 16) + .5f, float(index / 40 - 16) + .5f);
        p.Normalize();
        return p;
    };
    bool connected = true;
    for (int seed = 0; seed < 32; ++seed)
    {
        PrototypeWorld world;
        world.combat.seed = static_cast<std::uint64_t>(seed);
        world.Stream();
        std::array<bool, 1600> visited{};
        std::queue<int> frontier;
        constexpr int start = 20 * 40 + 20;
        frontier.push(start);
        visited[start] = true;
        const int offsets[] = {-1, 1, -40, 40};
        while (!frontier.empty())
        {
            const int current = frontier.front();
            frontier.pop();
            for (int offset : offsets)
            {
                const int next = current + offset;
                if (next < 0 || next >= 1600 || (offset == -1 && current % 40 == 0) ||
                    (offset == 1 && current % 40 == 39) || visited[next])
                    continue;
                if (world.CanOccupy(point(next)))
                {
                    visited[next] = true;
                    frontier.push(next);
                }
            }
        }
        for (int i = 0; i < 1600; ++i)
            connected = connected && (!world.CanOccupy(point(i)) || visited[i]);
        connected = connected && world.CanOccupy(LevelOne::Altar()) &&
                    world.CanOccupy(world.Player().position);
    }
    check(connected, "32 seeds: every walkable level-one tile connects to camp and altar");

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

    world.Player().position = Place(1, 0, 3.5f, 4.5f);
    world.combat.enemies.clear();
    world.combat.autoAttack = true;
    EnemyActor target;
    target.position = Place(1, 0, 6.5f, 4.5f);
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
    wall.position = Place(1, 0, 5.5f, 4.5f);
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
    world.combat.enemies[0].position = Place(2, 0, 4.5f, 4.5f);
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
    world.Die();
    world.Die();
    check(world.echoes.size() == 1 && world.combat.level == 2 && world.combat.weapon == 1 &&
              world.combat.bossDefeated && world.Player().health == world.combat.MaximumHealth(),
          "one death creates one heir and preserves growth and completion");
    std::cout << "Failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
