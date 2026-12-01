#include "stdafx.h"
#include "LevelOne.h"
#include "PrototypeWorld.h"
#include "PerformanceLog.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <istream>
#include <ostream>
#include <queue>

namespace prototype
{
    namespace
    {
        constexpr int GridSize = RegionGridSize;
        constexpr int GridOrigin = RegionGridOrigin;

        float X(const Position& p)
        {
            return float(p.cx * ChunkSize) + p.x;
        }

        float Y(const Position& p)
        {
            return float(p.cy * ChunkSize) + p.y;
        }

        Position At(float x, float y)
        {
            Position p = Place(0, 0, x, y);
            p.Normalize();
            return p;
        }
    }

    LevelOne::LevelOne()
    {
        playerId = scene->Create<PlayerActor>(0).Id();
        auto& screen = scene->Create<Actor>(0);
        screen.name = "Screen";
        scene->Create<ScreenActor>(screen.Id()).layer = ScreenLayer::Atmosphere;
        scene->Create<ScreenActor>(screen.Id()).layer = ScreenLayer::Interface;
        seed = static_cast<std::uint64_t>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
    }

    Position LevelOne::Camp()
    {
        return Place(0, 0, TownCenter, TownCenter);
    }

    Position LevelOne::Altar()
    {
        auto p = Place(0, 0, TownCenter + TownSize * .5f + 8, TownCenter);
        p.Normalize();
        return p;
    }

    bool LevelOne::AtEmberLair(const Position& position) const
    {
        return emberStage == EmberStage::Lair && Distance(position, Altar()) < 2.f;
    }

    bool LevelOne::InRegion(const Position& p)
    {
        return SettlementWorld::InSociety(p);
    }

    bool LevelOne::Reserved(const Position& p)
    {
        return Distance(p, Camp()) < 3.1f || Distance(p, Altar()) < 3.5f;
    }

    float LevelOne::MaximumHealth() const
    {
        return 100.f + (level - 1) * 12;
    }

    float LevelOne::Damage() const
    {
        return 12.f + (level - 1) * 4 + weapon * 5;
    }

    float LevelOne::ShotInterval() const
    {
        return (std::max)(.18f,
                          .95f * std::pow(.93f, float(level - 1)) * std::pow(.96f, float(weapon)));
    }

    float LevelOne::AttackRange() const
    {
        return 5.5f + (std::min)(level - 1, 10) * .08f;
    }

    float LevelOne::PickupRange() const
    {
        return magnetTime > 0 ? 12.f : 2.4f + (std::min)(level - 1, 10) * .08f;
    }

    int LevelOne::ExperienceNeeded() const
    {
        return 20 + (level - 1) * 15;
    }

    std::uint64_t LevelOne::Random()
    {
        ++sequence;
        return WorldHash(static_cast<std::int64_t>((seed ^ sequence) & 0x7fffffffffffffffULL),
                         static_cast<std::int64_t>(sequence & 0x7fffffffffffffffULL));
    }

    void LevelOne::Spawn(const PrototypeWorld& world)
    {
        if (enemies.size() >= RegularEnemyLimit + (bossActive ? 1 : 0))
            return;
        constexpr int approachesPerTown = 4;
        constexpr int townHabitatCount = SettlementWorld::TownCount * approachesPerTown;
        constexpr int habitatCount = townHabitatCount + 3;
        std::array<Position, habitatCount> anchors{};
        for (int town = 0; town < SettlementWorld::TownCount; ++town)
        {
            const auto center = SettlementWorld::Center(town);
            const auto origin = SettlementWorld::Origin(town);
            const int first = town * approachesPerTown;
            anchors[first] = At(X(origin) - 5.5f, Y(center));
            anchors[first + 1] = At(X(origin) + TownSize + 5.5f, Y(center));
            anchors[first + 2] = At(X(center), Y(origin) - 5.5f);
            anchors[first + 3] = At(X(center), Y(origin) + TownSize + 5.5f);
        }
        for (int site = 0; site < 3; ++site)
            anchors[townHabitatCount + site] = SettlementWorld::HuntingSite(site);

        std::array<int, habitatCount> population{};
        int total = 0;
        for (const auto& enemy : enemies)
        {
            if (enemy.boss || enemy.health <= 0)
                continue;
            const auto home = enemy.brainReady ? enemy.home : enemy.WorldPosition();
            int closest = 0;
            float nearest = Distance(home, anchors[0]);
            for (int site = 1; site < habitatCount; ++site)
            {
                const float distance = Distance(home, anchors[site]);
                if (distance < nearest)
                {
                    closest = site;
                    nearest = distance;
                }
            }
            ++population[closest];
            ++total;
        }
        if (total >= RegularEnemyLimit)
            return;

        std::array<int, habitatCount> order{};
        const int offset = int(Random() % habitatCount);
        for (int i = 0; i < habitatCount; ++i)
            order[i] = (i + offset) % habitatCount;
        std::stable_sort(order.begin(),
                         order.end(),
                         [&](int a, int b)
                         {
                             return population[a] < population[b];
                         });

        for (int site : order)
        {
            const auto anchor = anchors[site];
            auto packCenter = anchor;
            const int emptyHabitats = int(std::count(population.begin(), population.end(), 0));
            const int reserved = (std::max)(0, emptyHabitats - 1) * 3;
            const int available = (std::max)(1, int(RegularEnemyLimit) - total - reserved);
            const int packSize =
                (std::min)({3 + int(Random() % 3), int(RegularEnemyLimit) - total, available});
            int spawned = 0;
            for (int attempt = 0; attempt < 96; ++attempt)
            {
                const int spread = spawned > 0 ? 3 : site < townHabitatCount ? 4 : 7;
                const int dx = int(Random() % (spread * 2 + 1)) - spread;
                const int dy = int(Random() % (spread * 2 + 1)) - spread;
                const auto p =
                    At(std::floor(X(packCenter)) + .5f + dx, std::floor(Y(packCenter)) + .5f + dy);
                if (SettlementWorld::TownAt(p) >= 0 || Reserved(p) || !world.society.CanStand(p) ||
                    Distance(p, world.Player().WorldPosition()) < 4)
                    continue;
                bool occupied = false;
                for (const auto& enemy : enemies)
                    if (Distance(p, enemy.WorldPosition()) < 1.25f ||
                        (!enemy.boss && enemy.brainReady && Distance(p, enemy.home) < 1.25f))
                    {
                        occupied = true;
                        break;
                    }
                for (const auto& citizen : world.society.citizens)
                    occupied =
                        occupied || (citizen.health > 0 && Distance(p, citizen.position) < 2);
                if (occupied)
                    continue;

                auto& enemy = Scene().Create<EnemyActor>(0);
                enemy.species = static_cast<EnemySpecies>((site + population[site] + spawned) %
                                                          int(EnemySpecies::Count));
                if (spawned == 0)
                {
                    const auto rarity = Random() % 100;
                    enemy.rank = rarity < 20   ? EnemyRank::Rare
                                 : rarity < 65 ? EnemyRank::Champion
                                               : EnemyRank::Normal;
                    if (enemy.rank != EnemyRank::Normal)
                        enemy.affix =
                            static_cast<EnemyAffix>(1 + Random() % (int(EnemyAffix::Count) - 1));
                    packCenter = p;
                }
                enemy.health = enemy.maximumHealth = enemy.Profile().maximumHealth;
                enemy.SetWorldPosition(p);
                enemy.ResetBrain(p);
                enemy.strike = p;
                enemy.cooldown = .6f;
                PerformanceLog::Get().Event("enemy_spawned id=" + std::to_string(enemy.Id()) +
                                            " habitat=" + std::to_string(site) +
                                            " species=" + std::to_string(int(enemy.species)) +
                                            " rank=" + std::to_string(int(enemy.rank)) +
                                            " affix=" + std::to_string(int(enemy.affix)) + " x=" +
                                            std::to_string(X(p)) + " y=" + std::to_string(Y(p)));
                if (++spawned >= packSize)
                    return;
            }
            if (spawned > 0)
                return;
        }
    }

    void LevelOne::AddDrop(Position position, DropKind kind, int value)
    {
        // Coalesce same-kind drops instead of losing rewards in a long farming session.
        for (auto& drop : drops)
        {
            if (drop.kind == kind &&
                (Distance(drop.WorldPosition(), position) < 1.f || drops.size() >= 512))
            {
                drop.value = (std::min)(1000000, drop.value + value);
                return;
            }
        }
        LootActor drop;
        drop.position = position;
        drop.kind = kind;
        drop.value = value;
        Scene().Create<LootActor>(0, drop);
    }

    void LevelOne::Defeat(PrototypeWorld& world, const EnemyActor& enemy, bool playerCredit)
    {
        if (enemy.boss)
        {
            bossActive = false;
            bossDefeated = true;
            emberStage = EmberStage::Return;
            AddDrop(enemy.WorldPosition(), DropKind::Soul, 100);
            AddDrop(enemy.WorldPosition(), DropKind::Weapon, 2);
            AddDrop(enemy.WorldPosition(), DropKind::Healing, 100);
            AddRelic(enemy.WorldPosition(),
                     static_cast<RelicKind>(Random() % int(RelicKind::Count)),
                     10 + int(Random() % 3));
            world.notice = L"그라브의 목줄에서 흰 문 문양이 나왔습니다. 모닥불 마을에 전하세요.";
        }
        else if (playerCredit)
        {
            RewardHunt(world, enemy);
        }
        dirty = true;
    }

    void LevelOne::Update(PrototypeWorld& world, float dt)
    {
        if (!Scene().Enabled(world.Player().Id()))
            return;
        spawnTimer -= dt;
        if (spawnTimer <= 0)
        {
            Spawn(world);
            spawnTimer = enemies.size() < 100 ? .3f : 1.8f;
        }
    }

    void LevelOne::SaveChanges(PrototypeWorld& world)
    {
        if (!dirty)
            return;
        dirty = false;
        world.Save();
    }

    bool LevelOne::Interact(PrototypeWorld& world)
    {
        if (!AtEmberLair(world.Player().WorldPosition()))
            return false;
        if (bossActive)
            world.notice = L"보스 전투 중입니다. 붉은 공격 예고를 피하세요.";
        else
        {
            EnemyActor boss;
            boss.position = Altar();
            boss.strike = boss.position;
            boss.boss = true;
            boss.maximumHealth = boss.Profile().maximumHealth;
            boss.health = emberTorches ? 440 : boss.maximumHealth;
            boss.cooldown = 2;
            Scene().Create<EnemyActor>(0, boss);
            bossActive = true;
            world.notice = emberTorches ? L"횃불이 타오르자 그라브의 재가 벗겨집니다."
                                        : L"재 속에서 그라브가 기어 나옵니다.";
            world.Save();
        }
        return true;
    }

    void LevelOne::OnDeath()
    {
        PerformanceLog::Get().Event("player_growth_reset previous_level=" + std::to_string(level) +
                                    " previous_experience=" + std::to_string(experience) +
                                    " previous_weapon=" + std::to_string(weapon));
        level = 1;
        experience = 0;
        weapon = 0;
        relics = {};
        activeRelic = -1;
        Player().health = MaximumHealth();
        Player().ResetMovement();
        projectiles.RemoveIf(
            [](const ProjectileActor& shot)
            {
                return !shot.enemySource || shot.targetCitizen < 0;
            });
        invulnerable = 2;
        shotCooldown = 0;
        magnetTime = 0;
        // World completion and uncollected rewards survive; personal growth starts over.
        for (auto& enemy : enemies)
        {
            // Player rebirth must not heal or teleport enemies fighting independent NPCs.
            if (enemy.targetKind == EnemyTarget::Player)
            {
                enemy.targetKind = EnemyTarget::None;
                enemy.targetCitizen = -1;
                enemy.warning = 0;
                enemy.recovery = 0;
                enemy.attackMotion = {};
                enemy.perception = 0;
            }
        }
        dirty = false;
    }

}
