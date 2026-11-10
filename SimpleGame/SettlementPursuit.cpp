#include "SettlementWorld.h"
#include "PerformanceLog.h"
#include "PrototypeWorld.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace prototype
{
    namespace
    {
        constexpr float HideDuration = 30.f;
        constexpr float GuardSight = 12.f;
        constexpr float GuardLeash = 18.f;

        bool CanPursue(const Citizen& guard)
        {
            return guard.profession == Profession::Guard && guard.health > 0 &&
                   guard.health >= guard.maximumHealth * .4f && guard.hunger <= 65 &&
                   !guard.recovering;
        }
    }

    int SettlementWorld::WantedFine() const
    {
        return (std::min)(1000, playerCrime * 5);
    }

    float SettlementWorld::WantedSecondsRemaining() const
    {
        return (std::max)(0.f, HideDuration - wantedHiddenTime);
    }

    void SettlementWorld::ClearWanted(PrototypeWorld& world, int town, int amount)
    {
        playerCrime = 0;
        wantedHiddenTime = 0;
        wantedScan = 0;
        wantedPursued = false;
        wantedGuards = {};
        for (auto& citizen : citizens)
        {
            const bool retaliating = citizen.aggressor == -2;
            if (retaliating)
                citizen.aggressor = -1;
            if (citizen.health > 0 && citizen.activity == Activity::Raid && citizen.target == -2 &&
                (retaliating || citizen.profession != Profession::Raider))
                SetActivity(citizen, Activity::Rest, HomeDoor(citizen));
        }
        Record(world, SocietyEvent::WantedCleared, -1, -1, amount, town);
    }

    bool SettlementWorld::ClearWantedOnRebirth(PrototypeWorld& world)
    {
        if (playerCrime <= 0)
            return false;
        const int town = (std::max)(0, TownAt(world.Player().WorldPosition()));
        ClearWanted(world, town, -1);
        return true;
    }

    int SettlementWorld::GuardPursuitSlot(std::size_t index) const
    {
        for (std::size_t slot = 0; slot < wantedGuards.size(); ++slot)
            if (wantedGuards[slot].citizen == int(index))
                return int(slot);
        return -1;
    }

    void SettlementWorld::UpdateWanted(PrototypeWorld& world, float dt)
    {
        if (playerCrime == 0)
            return;
        if (world.deathEffect > 0 || world.Player().health <= 0)
        {
            wantedHiddenTime = 0;
            wantedScan = 0;
            wantedPursued = false;
            wantedGuards = {};
            return;
        }

        const auto player = world.Player().WorldPosition();
        const int town = TownAt(player);
        wantedScan -= dt;
        if (wantedScan <= 0)
        {
            wantedScan = .4f;
            wantedPursued = false;
            for (auto& pursuit : wantedGuards)
            {
                if (pursuit.citizen < 0)
                    continue;
                auto& guard = citizens[pursuit.citizen];
                const float distance = Distance(guard.position, player);
                const bool chasing =
                    CanPursue(guard) && guard.activity == Activity::Raid && guard.target == -2;
                if (chasing && distance <= GuardLeash && CanSee(guard.position, player))
                {
                    pursuit.lastSeen = player;
                    pursuit.lastSeenAt = world.clock;
                }
                if (!chasing || distance > GuardLeash || world.clock - pursuit.lastSeenAt > 2.5)
                {
                    if (guard.health > 0 && guard.activity == Activity::Raid &&
                        guard.target == -2 && guard.aggressor != -2)
                        SetActivity(guard, Activity::Rest, HomeDoor(guard));
                    pursuit = {};
                }
                else
                    wantedPursued = true;
            }

            if (InSociety(player) && std::any_of(wantedGuards.begin(),
                                                 wantedGuards.end(),
                                                 [](const GuardPursuit& pursuit)
                                                 {
                                                     return pursuit.citizen < 0;
                                                 }))
            {
                const float sight = town >= 0 ? GuardSight : 8.f;
                std::vector<std::pair<float, int>> nearby;
                for (std::size_t i = 0; i < citizens.size(); ++i)
                {
                    const auto& guard = citizens[i];
                    if (!CanPursue(guard) || (town >= 0 && guard.home != town) ||
                        GuardPursuitSlot(i) >= 0 || guard.activity == Activity::DeliverMail ||
                        guard.activity == Activity::Migrate ||
                        guard.activity == Activity::FightMonster ||
                        guard.activity == Activity::Flee ||
                        (guard.activity == Activity::Raid && guard.target != -2))
                        continue;
                    const float distance = Distance(guard.position, player);
                    if (distance <= sight && TownAt(guard.position) == guard.home &&
                        CanSee(guard.position, player))
                        nearby.emplace_back(distance, int(i));
                }
                std::sort(nearby.begin(), nearby.end());
                auto candidate = nearby.begin();
                for (auto& pursuit : wantedGuards)
                {
                    if (candidate == nearby.end())
                        break;
                    if (pursuit.citizen >= 0)
                        continue;
                    pursuit = {candidate->second, player, world.clock};
                    auto& guard = citizens[pursuit.citizen];
                    SetActivity(
                        guard, Activity::Raid, NavigationPosition(NavigationCell(player)), -2);
                    guard.decision = 0;
                    wantedPursued = true;
                    PerformanceLog::Get().Event(
                        "wanted_guard id=" + std::to_string(pursuit.citizen) +
                        " slot=" + std::to_string(&pursuit - wantedGuards.data()));
                    ++candidate;
                }
            }

            if (town < 0 && !wantedPursued)
                wantedPursued = std::any_of(citizens.begin(),
                                            citizens.end(),
                                            [&](const Citizen& c)
                                            {
                                                return c.health > 0 && c.aggressor == -2 &&
                                                       c.activity == Activity::Raid &&
                                                       c.target == -2 &&
                                                       Distance(c.position, player) <= 6;
                                            });
        }
        if (town >= 0 || wantedPursued)
            wantedHiddenTime = 0;
        else
        {
            wantedHiddenTime += dt;
            if (wantedHiddenTime >= HideDuration)
            {
                ClearWanted(world, 0, 0);
                world.notice = L"추격을 따돌렸습니다. 수배가 해제되었습니다.";
                world.Save();
            }
        }
    }

    Position SettlementWorld::PlayerChaseGoal(const PrototypeWorld& world,
                                              std::size_t index,
                                              int slot) const
    {
        const auto& citizen = citizens[index];
        auto target = world.Player().WorldPosition();
        if (slot >= 0)
            target = wantedGuards[slot].lastSeen;
        const auto direct = NavigationPosition(NavigationCell(target));
        if (slot == 0)
            return direct;

        auto approach = target;
        const bool close = Distance(citizen.position, target) <= 4.f;
        if (slot >= 1)
        {
            const float side = (slot == 1 ? -1.f : 1.f) * (close ? .9f : 2.5f);
            const float ahead = close ? 0.f : 1.4f;
            const float dx = world.Player().FacingX(), dy = world.Player().FacingY();
            approach.x += dx * ahead - dy * side;
            approach.y += dy * ahead + dx * side;
        }
        else
        {
            const float angle = float(index % 8) * .78539816f;
            const float offset = close ? .9f : 1.7f;
            approach.x += std::cos(angle) * offset;
            approach.y += std::sin(angle) * offset;
        }
        const int cell = NavigationCell(approach);
        if (cell < 0)
            return direct;
        approach = NavigationPosition(cell);
        if (!CanStand(approach) ||
            (close && (Distance(approach, target) >= 1.15f || !CanSee(approach, target))))
            return direct;
        return approach;
    }
}
