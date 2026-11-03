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

    std::wstring LevelOne::Objective() const
    {
        if (bossActive)
            return L"재 먹는 사냥개 그라브 · 붉은 예고 원을 피하세요";
        if (bossDefeated)
            return L"레벨 1 완료 · F로 제단 재도전 / 파밍은 계속할 수 있습니다";
        if (kills >= 12)
            return L"보스 해금! 모닥불 오른쪽 제단에 접근해 F로 소환하세요";
        if (collected == 0)
            return L"첫 파밍 · 마을 경계 밖에서 적 탐색 → 자동 사격 → 드랍 습득";
        return L"파밍 훈련 · 적 처치 " + std::to_wstring(kills) + L" / 12 → 보스 제단 해금";
    }

    std::uint64_t LevelOne::Random()
    {
        ++sequence;
        return WorldHash(static_cast<std::int64_t>((seed ^ sequence) & 0x7fffffffffffffffULL),
                         static_cast<std::int64_t>(sequence & 0x7fffffffffffffffULL));
    }

    void LevelOne::Spawn(const PrototypeWorld& world)
    {
        const auto player = world.Player().WorldPosition();
        if (!InRegion(player))
            return;
        Position anchor = player;
        const int town = SettlementWorld::TownAt(player);
        if (town >= 0)
        {
            // Large safe villages cannot fit the old player-centered spawn ring.
            // Populate the closest outskirts, without putting enemies inside homes/streets.
            const auto origin = SettlementWorld::Origin(town);
            const float left = X(origin), top = Y(origin);
            const std::array<Position, 4> exits = {At(left - 2, Y(player)),
                                                   At(left + TownSize + 2, Y(player)),
                                                   At(X(player), top - 2),
                                                   At(X(player), top + TownSize + 2)};
            float nearest = 1e9f;
            for (const auto& exit : exits)
            {
                const float distance = Distance(player, exit);
                if (InRegion(exit) && distance < nearest)
                {
                    anchor = exit;
                    nearest = distance;
                }
            }
        }

        int regularCount = 0;
        EnemyActor* dormant = nullptr;
        for (auto& enemy : enemies)
        {
            if (enemy.boss)
                continue;
            ++regularCount;
            // Reuse only distant, inactive regular encounters. Boss progress is never moved.
            bool nearbyCitizen = false;
            for (const auto& citizen : world.society.citizens)
                nearbyCitizen =
                    nearbyCitizen ||
                    (citizen.health > 0 && Distance(enemy.WorldPosition(), citizen.position) <=
                                               enemy.DetectionRange() + 3);
            if (!dormant && !enemy.Engaged() && !nearbyCitizen &&
                Distance(enemy.WorldPosition(), player) > ChunkSize * 2 &&
                Distance(enemy.WorldPosition(), anchor) > ChunkSize * 2)
                dormant = &enemy;
        }
        if (regularCount >= 10 && !dormant)
            return;

        for (int attempt = 0; attempt < 64; ++attempt)
        {
            const float angle = float(Random() % 6283) * .001f;
            const float distance = 6.5f + float(Random() % 300) * .01f;
            Position p =
                At(X(anchor) + std::cos(angle) * distance, Y(anchor) + std::sin(angle) * distance);
            p = At(std::floor(X(p)) + .5f, std::floor(Y(p)) + .5f);
            if (!InRegion(p) || !world.CanOccupy(p) || Distance(p, Camp()) < 5.2f ||
                SettlementWorld::TownAt(p) >= 0)
                continue;
            bool occupied = false;
            for (const auto& enemy : enemies)
                occupied = occupied || Distance(p, enemy.WorldPosition()) < 1;
            if (occupied)
                continue;
            const bool reused = regularCount >= 10;
            auto& enemy = reused ? *dormant : Scene().Create<EnemyActor>(0);
            enemy.SetWorldPosition(p);
            enemy.ResetBrain(p);
            enemy.strike = p;
            enemy.warning = 0;
            enemy.cooldown = 2;
            enemy.flash = 0;
            PerformanceLog::Get().Event(
                std::string(reused ? "enemy_relocated" : "enemy_spawned") +
                " id=" + std::to_string(enemy.Id()) + " x=" + std::to_string(X(p)) +
                " y=" + std::to_string(Y(p)) + " player_town=" + std::to_string(town) +
                " regular_count=" + std::to_string(reused ? regularCount : regularCount + 1));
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
            AddDrop(enemy.WorldPosition(), DropKind::Soul, 100);
            AddDrop(enemy.WorldPosition(), DropKind::Weapon, 2);
            AddDrop(enemy.WorldPosition(), DropKind::Healing, 100);
            world.notice = L"그라브 처치! 모닥불 마을을 위협하던 사냥개가 쓰러졌습니다.";
        }
        else if (playerCredit)
        {
            kills = (std::min)(1000000, kills + 1);
            world.society.playerGoods = (std::min)(999, world.society.playerGoods + 1);
            GainExperience(world, 3);
            AddDrop(enemy.WorldPosition(), DropKind::Soul, 8);
            if (kills % 4 == 0)
                AddDrop(enemy.WorldPosition(), DropKind::Weapon, 1);
            if (kills % 3 == 0)
                AddDrop(enemy.WorldPosition(), DropKind::Healing, 30);
            if (kills % 6 == 0)
                AddDrop(enemy.WorldPosition(), DropKind::Magnet, 10);
            if (kills == 12)
                world.notice = L"파밍 목표 달성! 오른쪽 제단에서 F를 눌러 보스에 도전하세요.";
        }
        dirty = true;
    }

    void LevelOne::Update(PrototypeWorld& world, float dt)
    {
        if (!Scene().Enabled(world.Player().Id()))
            return;
        if (!InRegion(world.Player().WorldPosition()))
        {
            projectiles.clear();
            return;
        }
        spawnTimer -= dt;
        if (spawnTimer <= 0)
        {
            Spawn(world);
            spawnTimer = bossActive ? 5.f : 2.5f;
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
        if (Distance(world.Player().WorldPosition(), Altar()) >= 2.f)
            return false;
        if (bossActive)
            world.notice = L"보스 전투 중입니다. 붉은 공격 예고를 피하세요.";
        else if (kills < 12)
            world.notice =
                L"적 12마리를 처치해 제단을 깨우세요. 현재 " + std::to_wstring(kills) + L"마리";
        else
        {
            EnemyActor boss;
            boss.position = Altar();
            boss.strike = boss.position;
            boss.boss = true;
            boss.health = boss.maximumHealth = 620;
            boss.cooldown = 2;
            Scene().Create<EnemyActor>(0, boss);
            bossActive = true;
            world.notice = L"재 먹는 사냥개 그라브 등장! 붉은 공격 예고를 피하세요.";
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
        Player().health = MaximumHealth();
        Player().ResetMovement();
        projectiles.clear();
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
                enemy.perception = 0;
            }
        }
        dirty = false;
    }

}
