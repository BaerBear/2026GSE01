#include "SettlementWorld.h"
#include "CitizenActor.h"
#include "PrototypeWorld.h"
#include "PerformanceLog.h"
#include <algorithm>
#include <cmath>
#include <queue>

namespace prototype
{
    namespace
    {
        constexpr int MoneyLimit = 1000000;

        int Cell(Position p)
        {
            p.Normalize();
            if (!LevelOne::InRegion(p))
                return -1;
            return (int(p.cy) * 8 + int(p.y) + 16) * 40 + int(p.cx) * 8 + int(p.x) + 16;
        }

        Position TileCenter(int cell)
        {
            auto p = Place(0, 0, float(cell % 40 - 16) + .5f, float(cell / 40 - 16) + .5f);
            p.Normalize();
            return p;
        }

        float Clamp(float value, float maximum)
        {
            return (std::max)(0.f, (std::min)(maximum, value));
        }
    }

    int SettlementWorld::TownAt(const Position& p)
    {
        if (p.cx == 0 && p.cy == 0)
            return 0;
        if (p.cx == -1 && p.cy == 1)
            return 1;
        return -1;
    }

    Position SettlementWorld::Center(int town)
    {
        return Place(town == 0 ? 0 : -1, town == 0 ? 0 : 1, 4.5f, 4.5f);
    }

    Position SettlementWorld::Market(int town)
    {
        auto p = Center(town);
        p.x = 2.5f;
        return p;
    }

    Position SettlementWorld::StudySite()
    {
        return Place(0, 0, 5.5f, 2.5f); // Reachable tile beside the ruined tower.
    }

    Position SettlementWorld::HuntingSite(int site)
    {
        const Position sites[] = {
            Place(-2, 0, 3.5f, 4.5f), Place(1, -1, 4.5f, 3.5f), Place(2, 1, 4.5f, 3.5f)};
        return sites[site % 3];
    }

    const wchar_t* SettlementWorld::TownName(int town)
    {
        return town == 0 ? L"라우의 모닥불 마을" : L"메마른 방앗간 마을";
    }

    const wchar_t* SettlementWorld::JobName(Profession job)
    {
        static const wchar_t* names[] = {
            L"모닥불지기", L"사냥꾼", L"상인", L"약탈자", L"학자", L"경비병"};
        return names[static_cast<int>(job)];
    }

    const wchar_t* SettlementWorld::ActivityName(Activity activity)
    {
        static const wchar_t* names[] = {
            L"회복·식사", L"사냥", L"거래·운송", L"약탈·추격", L"탐구", L"순찰", L"사망"};
        return names[static_cast<int>(activity)];
    }

    const wchar_t* SettlementWorld::AmbitionName(Ambition ambition)
    {
        static const wchar_t* names[] = {L"건강과 생존", L"부의 축적", L"깨달음"};
        return names[static_cast<int>(ambition)];
    }

    std::wstring SettlementWorld::Name(std::size_t index) const
    {
        static const wchar_t* names[] = {L"라우",
                                         L"이든",
                                         L"네아",
                                         L"로엔",
                                         L"카르",
                                         L"마렌",
                                         L"하르",
                                         L"리나",
                                         L"오린",
                                         L"벨",
                                         L"드란",
                                         L"테아"};
        if (index >= citizens.size())
            return L"여행자";
        if (citizens[index].heir >= 0)
            return L"계승자 " + std::to_wstring(citizens[index].heir + 1);
        return names[index % 12];
    }

    std::size_t SettlementWorld::Living() const
    {
        return std::count_if(citizens.begin(),
                             citizens.end(),
                             [](const Citizen& c)
                             {
                                 return c.health > 0;
                             });
    }

    int SettlementWorld::Nearest(const Position& p, float radius, bool alive) const
    {
        int result = -1;
        for (std::size_t i = 0; i < citizens.size(); ++i)
            if ((!alive || citizens[i].health > 0) && Distance(p, citizens[i].position) < radius)
            {
                radius = Distance(p, citizens[i].position);
                result = int(i);
            }
        return result;
    }

    int SettlementWorld::Price(int town) const
    {
        return (town == 0 ? 4 : 7) + (towns[town].stock < 12 ? 1 : 0);
    }

    bool SettlementWorld::Exchange(int town, int& coins, int& goods, bool buy, int price)
    {
        if (town < 0 || town > 1 || price < 1 || price > MoneyLimit || coins < 0 ||
            coins > MoneyLimit || goods < 0 || goods > 999)
            return false;
        auto& market = towns[town];
        if (buy)
        {
            if (coins < price || market.stock <= 0 || goods >= 999 ||
                market.treasury > MoneyLimit - price)
                return false;
            coins -= price;
            ++goods;
            --market.stock;
            market.treasury += price;
        }
        else
        {
            if (goods <= 0 || market.treasury < price || market.stock >= 10000 ||
                coins > MoneyLimit - price)
                return false;
            --goods;
            coins += price;
            ++market.stock;
            market.treasury -= price;
        }
        return true;
    }

    void SettlementWorld::PrepareTerrain(const PrototypeWorld& world)
    {
        for (int cy = -2; cy <= 2; ++cy)
            for (int cx = -2; cx <= 2; ++cx)
            {
                const auto chunk = world.GenerateChunk(cx, cy);
                for (int y = 0; y < 8; ++y)
                    for (int x = 0; x < 8; ++x)
                        walkable[(cy * 8 + y + 16) * 40 + cx * 8 + x + 16] =
                            chunk.tiles[y * 8 + x].prop == Prop::None;
            }
        terrainReady = true;
    }

    void SettlementWorld::Initialize(PrototypeWorld& world)
    {
        if (!terrainReady)
            PrepareTerrain(world);
        if (citizens.empty())
        {
            const Profession roles[] = {Profession::Keeper,
                                        Profession::Hunter,
                                        Profession::Hunter,
                                        Profession::Merchant,
                                        Profession::Raider,
                                        Profession::Scholar,
                                        Profession::Guard,
                                        Profession::Hunter,
                                        Profession::Merchant,
                                        Profession::Scholar,
                                        Profession::Raider,
                                        Profession::Guard};
            for (int i = 0; i < 12; ++i)
            {
                Citizen c;
                c.home = i < 7 ? 0 : 1;
                c.profession = roles[i];
                c.position = Center(c.home);
                c.position.x = 3.5f + float(i % 3);
                c.position.y = 3.5f + float(i % 2);
                c.destination = c.position;
                c.decision = float(i) * .17f;
                if (c.profession == Profession::Raider)
                {
                    c.weights = {{.15f, i == 4 ? .95f : .8f, .4f, .05f}};
                    c.position = HuntingSite(i % 3);
                }
                if (c.profession == Profession::Scholar)
                    c.weights = {{.1f, 0, .2f, .95f}};
                if (c.profession == Profession::Merchant)
                {
                    c.weights = {{.2f, .02f, 1.f, .15f}};
                    c.coins = 90;
                }
                if (c.profession == Profession::Guard || c.profession == Profession::Keeper)
                    c.ambition = Ambition::Vitality;
                else if (c.profession == Profession::Scholar)
                    c.ambition = Ambition::Insight;
                citizens.push_back(c);
            }
            PerformanceLog::Get().Event("society initialized citizens=12 villages=2 region=40x40");
        }
        // One independent citizen per real LifeRecord, never recreate a slain heir.
        while (heirsCreated < world.echoes.size())
        {
            const auto& echo = world.echoes[heirsCreated];
            Citizen c;
            c.heir = int(heirsCreated++);
            c.home = int(c.heir % 2);
            c.position = Center(c.home);
            // Do not appear on top of the newly respawned player.
            c.position = Place(c.home == 0 ? 0 : -1, c.home == 0 ? 0 : 1, 3.5f, 1.5f);
            c.destination = c.position;
            c.profession = echo.inherited.Pattern() == 0 ? Profession::Scholar : Profession::Hunter;
            c.ambition =
                c.profession == Profession::Scholar ? Ambition::Insight : Ambition::Vitality;
            c.weights = {{.4f + .15f * echo.inherited.Pattern(),
                          .05f + .12f * echo.inherited.Mood(),
                          .4f,
                          echo.inherited.Pattern() == 0 ? .9f : .3f}};
            citizens.push_back(c);
            Record(world, SocietyEvent::Birth, int(citizens.size() - 1), -1, c.heir, c.home);
        }
        while (actorsCreated < citizens.size())
        {
            auto& c = citizens[actorsCreated];
            int cell = Cell(c.position);
            if (cell < 0 || !walkable[cell])
                c.position = Center(c.home);
            auto& actor = world.Scene().Create<CitizenActor>(0);
            actor.record = actorsCreated++;
            actor.name = "Citizen";
            actor.position = c.position;
        }
    }

    void SettlementWorld::Record(
        PrototypeWorld& world, SocietyEvent kind, int actor, int subject, int amount, int town)
    {
        history.push_back({world.clock, kind, actor, subject, amount, town});
        PerformanceLog::Get().Event(
            "society_event sequence=" + std::to_string(history.size()) +
            " world_time=" + std::to_string(world.clock) + " kind=" + std::to_string(int(kind)) +
            " actor=" + std::to_string(actor) + " subject=" + std::to_string(subject) +
            " amount=" + std::to_string(amount) + " town=" + std::to_string(town));
    }

    void SettlementWorld::BeginTick(PrototypeWorld& world, float dt)
    {
        Initialize(world);
        playerAttackTimer = (std::max)(0.f, playerAttackTimer - dt);
        for (auto& stock : wildlife)
            stock = (std::min)(12.f, stock + dt * .12f);
        logTimer += dt;
        if (logTimer >= 10)
        {
            logTimer = 0;
            PerformanceLog::Get().Event("society_snapshot time=" + std::to_string(world.clock) +
                                        " living=" + std::to_string(Living()) +
                                        " events=" + std::to_string(history.size()) +
                                        " decisions_total=" + std::to_string(choicesMade) +
                                        " paths_total=" + std::to_string(pathsBuilt));
            for (std::size_t i = 0; i < citizens.size(); ++i)
            {
                const auto& c = citizens[i];
                PerformanceLog::Get().Event(
                    "citizen id=" + std::to_string(i) + " activity=" +
                    std::to_string(int(c.activity)) + " health=" + std::to_string(c.health) +
                    " coins=" + std::to_string(c.coins) + " goods=" + std::to_string(c.goods) +
                    " insight=" + std::to_string(c.insight) + " crime=" + std::to_string(c.crime));
            }
        }
    }

    void SettlementWorld::SetActivity(Citizen& c,
                                      Activity activity,
                                      Position destination,
                                      int target)
    {
        if (c.activity != activity || c.target != target)
            PerformanceLog::Get().Event(
                "citizen_action id=" + std::to_string(&c - citizens.data()) +
                " activity=" + std::to_string(int(activity)) + " target=" + std::to_string(target) +
                " health=" + std::to_string(c.health) + " hunger=" + std::to_string(c.hunger) +
                " raid_weight=" + std::to_string(c.weights[1]));
        c.activity = activity;
        c.destination = Cell(destination) >= 0 ? destination : Center(c.home);
        c.target = target;
        c.route.clear();
        c.waypoint = 0;
        c.work = 0;
        c.decision = 3;
    }

    void SettlementWorld::Decide(PrototypeWorld& world, std::size_t index)
    {
        auto& c = citizens[index];
        ++choicesMade;
        ++c.decisions;
        const auto random =
            WorldHash(static_cast<std::int64_t>(world.combat.seed % 1000000007) + int(index),
                      static_cast<std::int64_t>(c.decisions % 1000000007));
        if (c.health < c.maximumHealth * .4f || c.hunger > 65)
        {
            SetActivity(c, Activity::Rest, Center(c.home));
            return;
        }
        if (c.profession == Profession::Guard || c.profession == Profession::Keeper)
        {
            for (std::size_t i = 0; i < citizens.size(); ++i)
                if (i != index && citizens[i].health > 0 && citizens[i].crime > 0 &&
                    TownAt(citizens[i].position) == c.home)
                {
                    SetActivity(c, Activity::Raid, citizens[i].position, int(i));
                    return;
                }
            if (playerCrime > 0 && TownAt(world.Player().WorldPosition()) == c.home &&
                world.deathEffect <= 0)
            {
                SetActivity(c, Activity::Raid, world.Player().WorldPosition(), -2);
                return;
            }
            SetActivity(c,
                        c.health < c.maximumHealth ? Activity::Rest : Activity::Patrol,
                        Place(c.home == 0 ? 0 : -1,
                              c.home == 0 ? 0 : 1,
                              3.5f + float(random % 2),
                              2.5f + float((random / 2) % 4)));
            return;
        }
        if (c.goods > 0 && c.profession != Profession::Raider)
        {
            const int town = c.profession == Profession::Merchant ? 1 : c.home;
            SetActivity(c, Activity::Trade, Market(town));
            return;
        }
        // Utility scores are state dependent; high raid weight competes with survival needs.
        const float hunt = c.weights[0] + (c.coins < 15 ? .35f : 0);
        const float trade =
            c.weights[2] + (c.profession == Profession::Merchant && c.coins >= Price(0) ? .3f : 0);
        const float learn = c.weights[3] + (c.ambition == Ambition::Insight ? .2f : 0);
        int victim = -1;
        int wealth = 0;
        for (std::size_t i = 0; i < citizens.size(); ++i)
        {
            const auto& other = citizens[i];
            if (i == index || other.health <= 0 || other.profession == Profession::Raider ||
                Distance(c.position, other.position) > 18 ||
                (TownAt(other.position) >= 0 && c.weights[1] < .9f))
                continue;
            const int value = other.coins + other.goods * 5;
            if (value > wealth)
            {
                victim = int(i);
                wealth = value;
            }
        }
        if (world.deathEffect <= 0 && world.Player().health > 0 &&
            Distance(c.position, world.Player().WorldPosition()) < 10 &&
            (TownAt(world.Player().WorldPosition()) < 0 || c.weights[1] >= .9f) &&
            playerCoins + playerGoods * 5 > wealth)
        {
            victim = -2;
            wealth = playerCoins + playerGoods * 5;
        }
        const float raid = c.weights[1] * 1.4f + (wealth > 60 ? .15f : 0);
        if (victim != -1 && c.weights[1] > .5f &&
            raid >= (std::max)(hunt, (std::max)(trade, learn)))
        {
            SetActivity(c,
                        Activity::Raid,
                        victim == -2 ? world.Player().WorldPosition() : citizens[victim].position,
                        victim);
            return;
        }
        if (c.goods > 0 || trade >= (std::max)(hunt, learn))
            SetActivity(
                c, Activity::Trade, Market(c.profession == Profession::Merchant ? 0 : c.home));
        else if (learn > hunt)
            SetActivity(c, Activity::Study, StudySite());
        else
            SetActivity(c, Activity::Hunt, HuntingSite(int(random % 3)), int(random % 3));
    }

    void SettlementWorld::Move(Citizen& c, float dt)
    {
        if (Distance(c.position, c.destination) < .12f)
            return;
        if (c.waypoint >= c.route.size())
        {
            ++pathsBuilt;
            const int start = Cell(c.position), goal = Cell(c.destination);
            if (start < 0 || goal < 0 || !walkable[start] || !walkable[goal])
                return;
            std::array<int, 1600> previous;
            previous.fill(-1);
            previous[start] = start;
            std::queue<int> frontier;
            frontier.push(start);
            while (!frontier.empty() && previous[goal] < 0)
            {
                const int current = frontier.front();
                frontier.pop();
                for (int offset : {-1, 1, -40, 40})
                {
                    const int next = current + offset;
                    if (next < 0 || next >= 1600 || (offset == -1 && current % 40 == 0) ||
                        (offset == 1 && current % 40 == 39) || previous[next] >= 0 ||
                        !walkable[next])
                        continue;
                    previous[next] = current;
                    frontier.push(next);
                }
            }
            c.route.clear();
            c.waypoint = 0;
            if (previous[goal] < 0)
                return;
            for (int cell = goal; cell != start; cell = previous[cell])
                c.route.push_back(TileCenter(cell));
            c.route.push_back(TileCenter(start));
            std::reverse(c.route.begin(), c.route.end());
        }
        float remaining = dt * (c.profession == Profession::Raider ? 1.65f : 1.3f);
        while (remaining > 0 && c.waypoint < c.route.size())
        {
            const auto target = c.route[c.waypoint];
            const float distance = Distance(c.position, target);
            const float step = (std::min)(distance, remaining);
            if (distance > .0001f)
            {
                c.position.x += (float(target.cx - c.position.cx) * 8 + target.x - c.position.x) /
                                distance * step;
                c.position.y += (float(target.cy - c.position.cy) * 8 + target.y - c.position.y) /
                                distance * step;
                c.position.Normalize();
            }
            remaining -= step;
            if (distance <= step + .0001f)
                ++c.waypoint;
        }
    }

    void SettlementWorld::Damage(
        PrototypeWorld& world, int attacker, int victim, float amount, bool robbery)
    {
        if (victim < 0)
        {
            if (world.deathEffect > 0 || world.Player().health <= 0 ||
                world.combat.invulnerable > 0)
                return;
            world.Player().health = (std::max)(0.f, world.Player().health - amount);
            world.combat.invulnerable = .6f;
            if (robbery)
            {
                auto& raider = citizens[attacker];
                const int stolen = (std::min)({6, playerCoins, MoneyLimit - raider.coins});
                playerCoins -= stolen;
                raider.coins += stolen;
                raider.crime = (std::min)(1000, raider.crime + 1);
                Record(world,
                       SocietyEvent::Raid,
                       attacker,
                       -1,
                       stolen,
                       (std::max)(0, TownAt(raider.position)));
            }
            return;
        }
        auto& target = citizens[victim];
        if (target.health <= 0)
            return;
        target.health = (std::max)(0.f, target.health - amount);
        if (attacker < 0)
        {
            playerCrime = (std::min)(1000, playerCrime + 1);
            target.relationship[1] = Clamp(target.relationship[1] + 10, 100);
            target.relationship[3] = Clamp(target.relationship[3] + 12, 100);
            Record(world, SocietyEvent::Raid, -1, victim, 0, target.home);
        }
        if (robbery && attacker >= 0)
        {
            auto& source = citizens[attacker];
            const int stolen = (std::min)({6, target.coins, MoneyLimit - source.coins});
            target.coins -= stolen;
            source.coins += stolen;
            source.crime = (std::min)(1000, source.crime + 1);
            Record(world, SocietyEvent::Raid, attacker, victim, stolen, target.home);
        }
        if (target.health <= 0)
        {
            int& coins = attacker < 0 ? playerCoins : citizens[attacker].coins;
            int& goods = attacker < 0 ? playerGoods : citizens[attacker].goods;
            const int taken = (std::min)(target.coins, MoneyLimit - coins);
            const int items = (std::min)(target.goods, 999 - goods);
            coins += taken;
            goods += items;
            target.coins -= taken;
            target.goods -= items;
            target.activity = Activity::Dead;
            target.route.clear();
            Record(world, SocietyEvent::Death, attacker, victim, taken, target.home);
            if (speaker == victim)
                world.CloseDialogue();
        }
        else
            SetActivity(target,
                        Activity::Raid,
                        attacker < 0 ? world.Player().WorldPosition() : citizens[attacker].position,
                        attacker < 0 ? -2 : attacker);
    }

    void SettlementWorld::UpdateCitizen(PrototypeWorld& world, std::size_t index, float dt)
    {
        auto& c = citizens[index];
        if (c.health <= 0)
            return;
        c.hunger = Clamp(c.hunger + dt * .16f, 100);
        c.attack = (std::max)(0.f, c.attack - dt);
        c.decision -= dt;
        if (c.decision <= 0 && (c.activity == Activity::Patrol ||
                                (c.activity != Activity::Raid &&
                                 Distance(c.position, c.destination) > .2f && c.route.empty())))
            Decide(world, index);
        if (c.activity == Activity::Raid)
        {
            if (c.target == -1 || (c.target >= 0 && citizens[c.target].health <= 0) ||
                (c.target == -2 && (world.Player().health <= 0 || world.deathEffect > 0)))
            {
                Decide(world, index);
                return;
            }
            const auto target =
                c.target == -2 ? world.Player().WorldPosition() : citizens[c.target].position;
            if (!LevelOne::InRegion(target) || Distance(target, c.position) > 20 ||
                c.health < c.maximumHealth * .25f)
            {
                SetActivity(c, Activity::Rest, Center(c.home));
                return;
            }
            if (c.decision <= 0 || Cell(target) != Cell(c.destination))
            {
                c.destination = TileCenter(Cell(target));
                c.route.clear();
                c.waypoint = 0;
                c.decision = 1;
            }
            if (Distance(c.position, target) < 1.15f)
            {
                if (c.attack <= 0)
                {
                    c.attack = 1.4f;
                    const bool robbery = c.profession == Profession::Raider;
                    Damage(world,
                           int(index),
                           c.target,
                           c.profession == Profession::Guard ? 14.f : 8.f,
                           robbery);
                }
                return;
            }
        }
        Move(c, dt);
        if (Distance(c.position, c.destination) > .2f)
            return;
        c.work += dt;
        if (c.activity == Activity::Rest)
        {
            c.health =
                (std::min)(c.maximumHealth, c.health + dt * (towns[c.home].restored ? 7.f : 4.f));
            if (c.work >= 2)
            {
                c.work = 0;
                if (c.goods > 0)
                {
                    --c.goods;
                    c.hunger = Clamp(c.hunger - 30, 100);
                }
                else
                {
                    const int price = Price(c.home);
                    if (Exchange(c.home, c.coins, c.goods, true, price))
                    {
                        --c.goods;
                        c.hunger = Clamp(c.hunger - 30, 100);
                        Record(world, SocietyEvent::Trade, int(index), -1, -price, c.home);
                    }
                    else if (c.coins < price && towns[c.home].stock > 0)
                    {
                        --towns[c.home].stock; // Community ration for an insolvent resident.
                        c.hunger = Clamp(c.hunger - 30, 100);
                    }
                }
                c.hunger = Clamp(c.hunger - 5, 100);
            }
            if (c.health >= c.maximumHealth && c.hunger < 20)
                Decide(world, index);
        }
        else if (c.activity == Activity::Hunt && c.work >= 4)
        {
            const int site = c.target >= 0 ? c.target % 3 : 0;
            if (wildlife[site] >= 1 && c.goods <= 997)
            {
                wildlife[site] -= 1;
                c.goods += 2;
                c.health = (std::max)(1.f, c.health - 9.f);
                c.maximumHealth = (std::min)(160.f, c.maximumHealth + .3f);
                Record(world, SocietyEvent::Hunt, int(index), -1, 2, c.home);
            }
            SetActivity(c, Activity::Trade, Market(c.home));
        }
        else if (c.activity == Activity::Trade && c.work >= 2)
        {
            const int town = TownAt(c.position);
            bool traded = false;
            if (town >= 0)
            {
                const bool buy = c.profession == Profession::Merchant && c.goods == 0 && town == 0;
                const int price = Price(town);
                traded = Exchange(town, c.coins, c.goods, buy, price);
                if (traded)
                    Record(world, SocietyEvent::Trade, int(index), -1, buy ? -price : price, town);
            }
            if (!traded && c.goods > 0 && town >= 0 && towns[1 - town].treasury >= Price(1 - town))
                SetActivity(c, Activity::Trade, Market(1 - town));
            else if (!traded && c.goods == 0)
                SetActivity(c, Activity::Hunt, HuntingSite(int(index % 3)), int(index % 3));
            else
                Decide(world, index);
        }
        else if (c.activity == Activity::Study && c.work >= 6)
        {
            c.insight = Clamp(c.insight + 3, 100);
            c.clues |= 1u; // Ruin symbol: known first hand, not the world's hidden truth.
            c.maximumHealth = (std::min)(160.f, c.maximumHealth + .2f);
            Record(world, SocietyEvent::Insight, int(index), -1, int(c.insight), c.home);
            c.work = 0;
            if (c.hunger > 40 || c.insight >= 100)
                SetActivity(c, Activity::Rest, Center(c.home));
        }
        else if (c.activity == Activity::Patrol && c.work >= 3)
            Decide(world, index);
    }
}
