#include "LevelOne.h"
#include "PrototypeWorld.h"
#include "PerformanceLog.h"
#include <algorithm>

namespace prototype
{
    const wchar_t* LevelOne::RelicName(RelicKind kind)
    {
        const wchar_t* names[] = {L"산탄", L"관통", L"폭발"};
        return names[int(kind)];
    }

    const wchar_t* LevelOne::RelicGrade(int power)
    {
        if (power < 1 || power > 12)
            return L"없음";
        const wchar_t* names[] = {L"일반", L"마법", L"희귀", L"전설"};
        return names[(power - 1) / 3];
    }

    HuntingWeapon LevelOne::WeaponStats() const
    {
        HuntingWeapon result;
        if (activeRelic < 0 || activeRelic >= int(relics.size()) || relics[activeRelic] == 0)
            return result;
        const int power = relics[activeRelic];
        switch (static_cast<RelicKind>(activeRelic))
        {
        case RelicKind::Volley:
            result.shots = 1 + (power + 2) / 3;
            result.damageMultiplier = .55f + power * .02f;
            break;
        case RelicKind::Piercing:
            result.pierces = (power + 2) / 3;
            result.damageMultiplier = 1 + power * .025f;
            break;
        case RelicKind::Blast:
            result.blastRadius = 1.1f + power * .08f;
            result.damageMultiplier = 1 + power * .025f;
            break;
        case RelicKind::Count:
            break;
        }
        return result;
    }

    void LevelOne::CollectRelic(PrototypeWorld& world, RelicKind kind, int power)
    {
        const int slot = int(kind);
        if (slot < 0 || slot >= int(relics.size()) || power < 1 || power > 12)
            return;
        MarkDirty();
        if (power <= relics[slot])
        {
            GainExperience(world, 2 + power);
            return;
        }
        relics[slot] = power;
        if (activeRelic < 0)
            activeRelic = slot;
        world.notice = std::wstring(RelicGrade(power)) + L" " + RelicName(kind) + L" 유물 +" +
                       std::to_wstring(power) + L" 획득 · Q로 장착 유물 전환";
        PerformanceLog::Get().Event("hunt_relic type=" + std::to_string(slot) +
                                    " power=" + std::to_string(power));
    }

    void LevelOne::CycleRelic(PrototypeWorld& world)
    {
        for (int step = 1; step <= int(relics.size()); ++step)
        {
            const int slot = (activeRelic + step) % int(relics.size());
            if (relics[slot] <= 0)
                continue;
            activeRelic = slot;
            world.notice = std::wstring(RelicGrade(relics[slot])) + L" " +
                           RelicName(static_cast<RelicKind>(slot)) + L" 유물 +" +
                           std::to_wstring(relics[slot]) + L" 장착";
            MarkDirty();
            return;
        }
        world.notice = L"정예 몬스터를 사냥하면 전투 방식을 바꾸는 유물을 얻을 수 있습니다.";
    }

    void LevelOne::AddRelic(Position position, RelicKind kind, int power)
    {
        if (drops.size() >= 512)
        {
            AddDrop(position, DropKind::Soul, power * 3);
            return;
        }
        auto& drop = Scene().Create<LootActor>(0);
        drop.SetWorldPosition(position);
        drop.kind = DropKind::Relic;
        drop.relic = kind;
        drop.value = power;
    }

    void LevelOne::RewardHunt(PrototypeWorld& world, const EnemyActor& enemy)
    {
        const auto& stats = enemy.Profile();
        const bool weakness = enemy.recovery > 0;
        const int soul = stats.soulReward + (weakness ? stats.soulReward / 2 : 0);
        const int experience = (std::max)(3, stats.soulReward / 3) + (weakness ? 2 : 0);
        const auto roll = Random();
        kills = (std::min)(1000000, kills + 1);
        world.society.playerGoods = (std::min)(999, world.society.playerGoods + 1);
        GainExperience(world, experience);
        AddDrop(enemy.WorldPosition(), DropKind::Soul, soul);
        const bool elite = enemy.rank != EnemyRank::Normal;
        if (elite || kills % 4 == 0 || roll % 100 < (weakness ? 18u : 8u))
            AddDrop(enemy.WorldPosition(), DropKind::Weapon, 1);
        if (elite || kills % 3 == 0 || (roll >> 16) % 100 < 12)
            AddDrop(enemy.WorldPosition(), DropKind::Healing, 30);
        if (kills % 6 == 0 || (roll >> 32) % 100 < 4)
            AddDrop(enemy.WorldPosition(), DropKind::Magnet, 10);
        int relicPower = 0;
        if (elite || (roll >> 48) % 100 < 4)
        {
            relicPower = 1 + int(Random() % 6);
            if (enemy.rank == EnemyRank::Champion)
                relicPower = 4 + int(Random() % 6);
            else if (enemy.rank == EnemyRank::Rare)
                relicPower = Random() % 100 < 20 ? 10 + int(Random() % 3) : 7 + int(Random() % 3);
            AddRelic(enemy.WorldPosition(),
                     static_cast<RelicKind>(Random() % int(RelicKind::Count)),
                     relicPower);
        }
        PerformanceLog::Get().Event(
            "hunt_reward enemy=" + std::to_string(enemy.Id()) +
            " species=" + std::to_string(int(enemy.species)) +
            " rank=" + std::to_string(int(enemy.rank)) + " weakness=" + std::to_string(weakness) +
            " soul=" + std::to_string(soul) + " experience=" + std::to_string(experience) +
            " relic_power=" + std::to_string(relicPower));
    }
}
