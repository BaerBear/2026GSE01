#include "stdafx.h"
#include "Prototype.h"
#include "PrototypeWorld.h"
#include "EchoActor.h"
#include <algorithm>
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
    bool clearWaysides = true;
    int waysideCamps = 0, waysideRuins = 0;
    std::array<bool, 3> covers{};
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
        for (const auto& entry : world.chunks)
        {
            const auto& chunk = entry.second;
            for (const auto& tile : chunk.tiles)
            {
                if (tile.cover == GroundCover::None)
                    continue;
                covers[std::size_t(tile.cover) - 1] = true;
                clearWaysides = clearWaysides && tile.town < 0 && !tile.road && tile.prop == Prop::None;
            }
            if (chunk.waysideTile < 0)
                continue;
            const auto site = Place(entry.first.first,
                                    entry.first.second,
                                    chunk.waysideTile % ChunkSize + .5f,
                                    chunk.waysideTile / ChunkSize + .5f);
            clearWaysides = clearWaysides && !SettlementWorld::IsRoad(site) && world.CanOccupy(site);
            waysideCamps += chunk.waysideCamp;
            waysideRuins += !chunk.waysideCamp;
        }
        world.combat.Update(world, .01f);
        outskirtsSpawned = outskirtsSpawned && !world.combat.enemies.empty();
        for (const auto& enemy : world.combat.enemies)
            outskirtsSpawned =
                outskirtsSpawned && SettlementWorld::TownAt(enemy.WorldPosition()) < 0 &&
                world.society.CanStand(enemy.WorldPosition()) && world.Scene().Visible(enemy.Id());
    }
    check(connected, "32 seeds: every walkable level-one tile connects to camp and altar");
    check(outskirtsSpawned,
          "32 seeds: regional spawn populates walkable wilderness even when starting in town");
    check(clearWaysides && waysideCamps > 0 && waysideRuins > 0 && covers[0] && covers[1] && covers[2],
          "32 seeds: camps, ruins and three ground covers keep routes passable");

    {
        PrototypeWorld encounters;
        encounters.combat.seed = 2026;
        encounters.Player().SetWorldPosition(Place(100, 100, 8.5f, 8.5f));
        encounters.Stream();
        for (std::size_t i = 0; i < LevelOne::RegularEnemyLimit; ++i)
            encounters.combat.Update(encounters, 3.f);
        bool everyTown = true;
        std::array<bool, int(EnemySpecies::Count)> species{};
        for (const auto& enemy : encounters.combat.enemies)
            species[static_cast<int>(enemy.species)] = true;
        for (int town = 0; town < SettlementWorld::TownCount; ++town)
        {
            std::array<bool, 4> approaches{};
            const auto center = SettlementWorld::Center(town);
            for (const auto& enemy : encounters.combat.enemies)
            {
                if (Distance(enemy.home, center) > 44)
                    continue;
                const float dx = float(enemy.home.cx - center.cx) * ChunkSize + enemy.home.x - center.x;
                const float dy = float(enemy.home.cy - center.cy) * ChunkSize + enemy.home.y - center.y;
                const int approach = std::abs(dx) > std::abs(dy) ? (dx < 0 ? 0 : 1)
                                                                : (dy < 0 ? 2 : 3);
                approaches[approach] = true;
            }
            everyTown = everyTown && approaches[0] && approaches[1] && approaches[2] && approaches[3];
        }
        check(
            everyTown && std::all_of(species.begin(),
                                     species.end(),
                                     [](bool seen)
                                     {
                                         return seen;
                                     }),
            "every town approach and all four enemy profiles populate without the player nearby");
        const auto regular = encounters.combat.enemies.size();
        const auto firstId = encounters.combat.enemies[0].Id();
        const auto firstPosition = encounters.combat.enemies[0].WorldPosition();
        auto& boss = encounters.Scene().Create<EnemyActor>(0);
        boss.SetWorldPosition(LevelOne::Altar());
        boss.strike = boss.WorldPosition();
        boss.boss = true;
        boss.health = 123;
        boss.maximumHealth = 620;
        encounters.combat.kills = 12;
        encounters.combat.bossActive = true;
        encounters.combat.emberStage = EmberStage::Lair;
        const auto previousSequence = encounters.combat.sequence;
        encounters.combat.Update(encounters, 6.f);
        check(regular == LevelOne::RegularEnemyLimit &&
                  encounters.combat.enemies.size() == regular + 1 &&
                  encounters.combat.sequence == previousSequence &&
                  encounters.combat.enemies[0].Id() == firstId &&
                  Distance(encounters.combat.enemies[0].WorldPosition(), firstPosition) < .001f,
              "regional cap preserves existing actors, position and boss progress");
        std::stringstream encounterSave;
        encounters.combat.Write(encounterSave);
        LevelOne restoredEncounters;
        const bool read = restoredEncounters.Read(encounterSave);
        check(read && restoredEncounters.enemies.size() == regular + 1 &&
                  restoredEncounters.enemies[0].species == encounters.combat.enemies[0].species,
              "regional population and species survive combat save reload");
    }

    {
        PrototypeWorld hunt;
        hunt.combat.seed = 2026;
        hunt.combat.autoAttack = false;
        hunt.Player().SetWorldPosition(Place(3, 0, 4.5f, 7.5f));
        hunt.Stream();
        hunt.combat.CollectRelic(hunt, RelicKind::Volley, 4);
        check(hunt.combat.activeRelic == int(RelicKind::Volley) &&
                  hunt.combat.WeaponStats().shots == 3,
              "first magic volley relic equips a three-shot hunting weapon");
        hunt.combat.CollectRelic(hunt, RelicKind::Piercing, 8);
        hunt.combat.CycleRelic(hunt);
        const int experience = hunt.combat.experience;
        hunt.combat.CollectRelic(hunt, RelicKind::Piercing, 3);
        check(hunt.combat.activeRelic == int(RelicKind::Piercing) &&
                  hunt.combat.WeaponStats().pierces == 3 && hunt.combat.relics[1] == 8 &&
                  hunt.combat.experience == experience + 5,
              "relic switching preserves the better roll and converts duplicates to experience");
        hunt.combat.CollectRelic(hunt, RelicKind::Blast, 12);
        hunt.combat.CycleRelic(hunt);
        check(hunt.combat.activeRelic == int(RelicKind::Blast) &&
                  hunt.combat.WeaponStats().blastRadius > 2,
              "legendary blast relic equips an area-damage weapon");

        std::array<ActorId, 3> victims{};
        for (std::size_t i = 0; i < victims.size(); ++i)
        {
            auto& enemy = hunt.Scene().Create<EnemyActor>(0);
            enemy.SetWorldPosition(Place(3, 0, 6.5f + float(i) * 2, 7.5f));
            victims[i] = enemy.Id();
        }
        ActorUpdateContext context;
        context.world = &hunt;
        context.dt = .05f;
        auto& piercing = hunt.Scene().Create<ProjectileActor>(0);
        piercing.SetWorldPosition(hunt.Player().WorldPosition());
        piercing.dx = 1;
        piercing.remaining = 10;
        piercing.damage = 10;
        piercing.pierces = 2;
        const auto shotId = piercing.Id();
        for (int step = 0; step < 30; ++step)
        {
            auto shot = static_cast<ProjectileActor*>(hunt.Scene().Find(shotId));
            if (!shot)
                break;
            shot->Update(context);
        }
        bool hitOnce = true;
        for (const auto id : victims)
        {
            const auto enemy = static_cast<const EnemyActor*>(hunt.Scene().Find(id));
            hitOnce = hitOnce && enemy && enemy->health == 22;
        }
        check(hitOnce, "piercing hits three distinct enemies once each across collision substeps");
        hunt.combat.enemies.clear();
        for (int i = 0; i < 2; ++i)
        {
            auto& enemy = hunt.Scene().Create<EnemyActor>(0);
            enemy.SetWorldPosition(Place(3, 0, 6.5f + i, 7.5f));
        }
        auto& blast = hunt.Scene().Create<ProjectileActor>(0);
        blast.SetWorldPosition(hunt.Player().WorldPosition());
        blast.dx = 1;
        blast.remaining = 6;
        blast.damage = 20;
        blast.blastRadius = 2;
        const auto blastId = blast.Id();
        for (int step = 0; step < 12; ++step)
        {
            auto shot = static_cast<ProjectileActor*>(hunt.Scene().Find(blastId));
            if (!shot)
                break;
            shot->Update(context);
        }
        check(hunt.combat.enemies[0].health == 12 && hunt.combat.enemies[1].health == 19 &&
                  !hunt.Scene().OfType(std::type_index(typeid(BlastActor))).empty(),
              "blast damages its primary target and nearby enemy through a scene-owned effect");

        auto& elite = hunt.Scene().Create<EnemyActor>(0);
        elite.species = EnemySpecies::ForestBear;
        elite.rank = EnemyRank::Rare;
        elite.affix = EnemyAffix::Armored;
        elite.maximumHealth = elite.Profile().maximumHealth;
        elite.health = elite.maximumHealth - 7;
        elite.recovery = .5f;
        elite.cooldown = 1;
        std::stringstream huntingSave;
        hunt.combat.Write(huntingSave);
        LevelOne loadedHunt;
        check(loadedHunt.Read(huntingSave) && loadedHunt.relics == hunt.combat.relics &&
                  loadedHunt.activeRelic == hunt.combat.activeRelic &&
                  loadedHunt.enemies[2].rank == EnemyRank::Rare &&
                  loadedHunt.enemies[2].affix == EnemyAffix::Armored &&
                  loadedHunt.enemies[2].recovery == .5f &&
                  loadedHunt.enemies[2].maximumHealth == elite.maximumHealth,
              "loot save preserves relic builds, wounded elite identity and vulnerability");
        elite.recovery = 0;
        const int kills = hunt.combat.kills;
        elite.TakeDamage(hunt, 10000);
        bool rareLoot = false;
        for (const auto& drop : hunt.combat.drops)
            rareLoot = rareLoot || (drop.kind == DropKind::Relic && drop.value >= 7);
        check(rareLoot && hunt.combat.kills == kills + 1,
              "a rare elite kill guarantees a rare-or-better relic exactly once");
        hunt.combat.OnDeath();
        check(hunt.combat.activeRelic == -1 && hunt.combat.relics == std::array<int, 3>{},
              "rebirth resets equipped and stored hunting relics with personal growth");
    }

    {
        PrototypeWorld growth;
        growth.combat.seed = 2026;
        growth.combat.autoAttack = false;
        growth.Player().SetWorldPosition(Place(3, 0, 4.5f, 7.5f));
        growth.Stream();
        auto& fight = growth.combat;
        fight.emberStage = EmberStage::Complete;
        fight.bossDefeated = true;
        growth.society.ledger = 2;
        fight.RefreshSkillDiscoveries(growth);
        fight.level = 7;
        fight.skills.points = 6;
        for (int i = 0; i < PlayerSkills::Count; ++i)
        {
            const auto skill = static_cast<SkillId>(i);
            check(fight.skills.Train(growth, skill, 0) && fight.skills.Train(growth, skill, 2),
                  "quest discovery and points permit learning a skill and choosing its branch");
        }
        check(fight.skills.points == 0 && !fight.skills.Train(growth, SkillId::SoulWave, 2),
              "skill training cannot spend points twice");
        fight.skills.OnDash(growth);
        check(fight.skills.ShotMultiplier() > 1 && fight.invulnerable > 0 &&
                  fight.skills.cooldowns[int(SkillId::DashShot)] > 0,
              "guarded dash prepares a timed empowered shot and brief protection");
        for (int i = 0; i < 3; ++i)
        {
            auto& enemy = growth.Scene().Create<EnemyActor>(0);
            enemy.SetWorldPosition(Place(3, 0, 6.5f + i, 7.5f));
        }
        check(fight.skills.Use(growth, SkillId::HunterMark) &&
                  !fight.skills.Use(growth, SkillId::HunterMark) && fight.enemies[0].markTime > 0 &&
                  fight.enemies[2].markTime > 0,
              "linked mark reaches nearby targets and enforces its cooldown");
        const float before = fight.enemies[0].health;
        const float multiplier = fight.enemies[0].markMultiplier;
        fight.enemies[0].TakeDamage(growth, 10);
        check(std::abs(fight.enemies[0].health - (before - 10 * multiplier)) < .0001f,
              "marked targets receive the advertised player damage bonus");
        growth.Player().health = 80;
        check(fight.skills.Use(growth, SkillId::SoulWave) && growth.Player().health == 88 &&
                  !fight.skills.Use(growth, SkillId::SoulWave),
              "soul recovery wave heals for actual targets and cannot bypass its cooldown");
        std::stringstream skillSave;
        fight.Write(skillSave);
        LevelOne loadedSkills;
        check(loadedSkills.Read(skillSave) && loadedSkills.skills.discovered == 7 &&
                  loadedSkills.skills.learned[int(SkillId::SoulWave)].branch == 2 &&
                  loadedSkills.skills.cooldowns[int(SkillId::HunterMark)] > 0 &&
                  loadedSkills.skills.dashShotTime == 3 && loadedSkills.enemies[0].markTime > 0,
              "skill branches, cooldowns, prepared shots and enemy marks survive reload");
        fight.OnDeath();
        check(fight.skills.discovered == 7 && fight.skills.points == 0 &&
                  fight.skills.learned[0].rank == 0 && fight.skills.cooldowns[2] == 0 &&
                  fight.skills.dashShotTime == 0 && fight.enemies[0].markTime == 0,
              "death resets invested skills and effects while preserving discovered techniques");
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
              world.combat.MaximumHealth() == 104 && world.combat.Damage() == 12 &&
              world.combat.ShotInterval() == initialInterval && world.combat.skills.points == 1,
          "level growth grants a skill point and modest health without automatic attack bonuses");
    collect(DropKind::Weapon, 1);
    check(world.combat.weapon == 1 && world.combat.Damage() == 17 &&
              world.combat.ShotInterval() < initialInterval && world.combat.AttackRange() > 5.5f,
          "equipment growth improves damage, firing speed and range");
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
    const auto& motion = world.Player().attackMotion;
    check(motion.Active(world.clock) && motion.kind == AttackKind::Ranged && motion.aimX > 0 &&
              !motion.Active(world.clock + 1),
          "automatic shot starts a finite bow motion aimed at the target");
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
    check(!world.combat.Interact(world) && !world.combat.bossActive,
          "kills alone do not reveal the lair");
    world.combat.kills = 0;
    for (auto& citizen : world.society.citizens)
        citizen.position = SettlementWorld::Center(1);
    world.Player().SetWorldPosition(SettlementWorld::Market(0));
    world.Interact();
    check(world.dialogueOpen && world.EmberDialogueChoices(), "board replaces an absent witness");
    world.Choose(1);
    check(world.combat.emberStage == EmberStage::Rumor,
          "extra testimony can be read before accepting");
    world.Choose(0);
    world.CloseDialogue();
    world.Player().SetWorldPosition(SettlementWorld::StudySite());
    world.Interact();
    check(world.combat.emberStage == EmberStage::Testimony && world.echoes.empty(),
          "investigation advances without a player death");
    world.Player().SetWorldPosition(SettlementWorld::Market(0));
    world.society.playerGoods = 0;
    world.Interact();
    world.Choose(0);
    check(world.combat.emberStage == EmberStage::Testimony,
          "an unaffordable torch choice does not advance or spend resources");
    world.society.playerGoods = 1;
    world.Choose(0);
    world.Choose(0);
    world.CloseDialogue();
    check(world.combat.emberStage == EmberStage::Lair && world.combat.emberTorches &&
              world.society.playerGoods == 0,
          "prepared approach spends one item and reveals the lair once");
    world.Player().SetWorldPosition(LevelOne::Altar());
    world.Interact();
    bool weakenedBoss = false;
    for (const auto& enemy : world.combat.enemies)
        if (enemy.boss)
            weakenedBoss = enemy.health == 440;
    check(world.combat.bossActive && weakenedBoss,
          "story reveals a weaker boss with torches even with zero kills");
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
    check(world.combat.bossDefeated && !world.combat.bossActive &&
              world.combat.emberStage == EmberStage::Return,
          "boss defeat records completion and rewards");
    world.Player().SetWorldPosition(SettlementWorld::Market(0));
    world.Interact();
    world.Choose(0);
    world.CloseDialogue();
    check(world.combat.emberStage == EmberStage::Complete && world.society.towns[0].restored &&
              world.society.towns[0].relief >= 3 && world.EmberObjective(),
          "reporting the evidence restores the refuge and points to the ledger");
    std::stringstream save;
    save << std::setprecision(17);
    world.combat.Write(save);
    LevelOne restored;
    check(restored.Read(save) && restored.seed == world.combat.seed && restored.level == 2 &&
              restored.weapon == 1 && restored.bossDefeated &&
              restored.emberStage == EmberStage::Complete && restored.emberTorches &&
              restored.drops.size() == world.combat.drops.size(),
          "combat state round trip preserves growth, enemies and loot");
    std::stringstream damaged("LEVEL_ONE_1 invalid");
    check(!restored.Read(damaged), "invalid combat data is rejected");
    std::istringstream formerBoss("LEVEL_ONE_5\n2026 0 1 0 0 12 0 1 0 1 0 0 0\n0\n0\n");
    LevelOne migrated;
    check(migrated.Read(formerBoss) && migrated.bossDefeated &&
              migrated.emberStage == EmberStage::Return,
          "an older defeated boss loads at the report stage");
    std::istringstream beforeLoot("LEVEL_ONE_6\n2026 0 1 0 0 0 0 0 0 1 0 0 0 0 0\n1\n"
                                  "3 0 8.5 7.5 3 0 9.5 7.5 0 32 32 .5 0 "
                                  "3 0 8.5 7.5 3 0 8.5 7.5 3 0 8.5 7.5 0 -1 0 0 0\n0\n");
    LevelOne oldLoot;
    check(oldLoot.Read(beforeLoot) && oldLoot.enemies.size() == 1 &&
              oldLoot.enemies[0].rank == EnemyRank::Normal && oldLoot.activeRelic == -1,
          "pre-loot saves preserve their monsters without inventing equipment or elite ranks");
    std::istringstream oldGrowth("LEVEL_ONE_8\n2026 0 10 0 0 0 0 0 0 1 0 0 0 0 0 -1 0 0 0\n0\n0\n");
    float previousHealthLimit = 0;
    LevelOne migratedGrowth;
    check(
        migratedGrowth.Read(oldGrowth, &previousHealthLimit) && previousHealthLimit == 208 &&
            migratedGrowth.MaximumHealth() == 136 && migratedGrowth.skills.points == 9 &&
            migratedGrowth.Damage() == 12,
        "old levels refund skill points and retain their original health limit for safe migration");
    PrototypeWorld unprepared;
    unprepared.combat.emberStage = EmberStage::Testimony;
    unprepared.OpenEmberDialogue(0);
    unprepared.Choose(1);
    unprepared.CloseDialogue();
    unprepared.Player().SetWorldPosition(LevelOne::Altar());
    unprepared.Interact();
    check(unprepared.combat.bossActive && !unprepared.combat.emberTorches &&
              unprepared.combat.enemies[0].health == 620,
          "following the trail without supplies starts the full-strength fight");
    std::istringstream legacyCombatInput("LEVEL_ONE_1\n2026 0 1 0 0 0 0 0 0 1 0 0 0\n"
                                         "1\n1 0 3.5 4.5 1 0 3.5 4.5 0 32 32 1 0\n0\n");
    LevelOne legacyCombat;
    check(legacyCombat.Read(legacyCombatInput) && legacyCombat.enemies.size() == 1 &&
              legacyCombat.enemies[0].health == 32 &&
              SettlementWorld::TownAt(legacyCombat.enemies[0].WorldPosition()) == 0 &&
              legacyCombat.enemies[0].species == EnemySpecies::Wolf,
          "legacy enemy retains its position and is interpreted as a wolf");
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
