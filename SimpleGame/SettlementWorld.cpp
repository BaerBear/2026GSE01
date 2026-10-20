#include "SettlementWorld.h"
#include "CitizenActor.h"
#include "PrototypeWorld.h"
#include "PerformanceLog.h"
#include <algorithm>
#include <cmath>
#include <queue>
#include <functional>
#include <unordered_map>
#include <tuple>

namespace prototype
{
    namespace
    {
        constexpr int MoneyLimit = 1000000;

        struct TownDefinition
        {
            const wchar_t* name;
            int price;
        };

        const std::array<TownDefinition, SettlementWorld::TownCount> TownDefinitions{
            {{L"라우의 모닥불 마을", 4},
             {L"메마른 방앗간 마을", 7},
             {L"검은 소나무 마을", 5},
             {L"잿빛 우물 마을", 6},
             {L"새벽 종탑 마을", 8},
             {L"붉은 채석장 마을", 5},
             {L"안개 나루 마을", 7}}};
        const std::array<const wchar_t*, SettlementWorld::LegacyCitizenCount> ResidentNames{
            {L"라우", L"이든",   L"네아", L"로엔", L"카르", L"마렌", L"하르", L"리나", L"오린",
             L"벨",   L"드란",   L"테아", L"엘다", L"브란", L"미라", L"로크", L"세린", L"토르",
             L"이셀", L"다렌",   L"노아", L"바르", L"에린", L"가렌", L"루멘", L"시온", L"아델",
             L"케인", L"이리스", L"루트", L"모라", L"가론", L"베라", L"제크", L"레나", L"도른",
             L"네리", L"리온",   L"유나", L"베크", L"아린", L"세드"}};

        int Cell(Position p)
        {
            return SettlementWorld::NavigationCell(p);
        }

        Position TileCenter(int cell)
        {
            return SettlementWorld::NavigationPosition(cell);
        }

        float Clamp(float value, float maximum)
        {
            return (std::max)(0.f, (std::min)(maximum, value));
        }
    }

    Position SettlementWorld::Market(int town)
    {
        auto p = Center(town);
        p.x -= 3;
        p.Normalize();
        return p;
    }

    Position SettlementWorld::StudySite()
    {
        auto p = RuinSite();
        p.x -= 1;
        p.Normalize();
        return p;
    }

    Position SettlementWorld::RuinSite()
    {
        return Place(0, 0, TownCenter + 4, TownCenter - 4);
    }

    Position SettlementWorld::Shrine(int town)
    {
        auto p = Center(town);
        p.y -= 3;
        p.Normalize();
        return p;
    }

    Position SettlementWorld::HuntingSite(int site)
    {
        const Position sites[] = {Place(0, 0, TownCenter + 60, TownCenter),
                                  Place(0, 0, TownCenter - 60, TownCenter),
                                  Place(0, 0, TownCenter, TownCenter - 60)};
        auto p = sites[site % 3];
        p.Normalize();
        return p;
    }

    const wchar_t* SettlementWorld::TownName(int town)
    {
        return town >= 0 && town < TownCount ? TownDefinitions[town].name : L"야외";
    }

    const wchar_t* SettlementWorld::JobName(Profession job)
    {
        static const wchar_t* names[] = {
            L"모닥불지기", L"사냥꾼", L"상인", L"약탈자", L"학자", L"경비병"};
        return names[static_cast<int>(job)];
    }

    const wchar_t* SettlementWorld::ActivityName(Activity activity)
    {
        static const wchar_t* names[] = {L"회복·식사",
                                         L"사냥",
                                         L"거래·운송",
                                         L"약탈·추격",
                                         L"탐구",
                                         L"순찰",
                                         L"사망",
                                         L"우편 배달",
                                         L"이주 중"};
        return names[static_cast<int>(activity)];
    }

    const wchar_t* SettlementWorld::AmbitionName(Ambition ambition)
    {
        static const wchar_t* names[] = {L"건강과 생존", L"부의 축적", L"깨달음"};
        return names[static_cast<int>(ambition)];
    }

    std::wstring SettlementWorld::Name(std::size_t index) const
    {
        if (index >= citizens.size())
            return L"여행자";
        if (citizens[index].heir >= 0)
            return L"계승자 " + std::to_wstring(citizens[index].heir + 1);
        const int roster = citizens[index].rosterId;
        if (roster >= 0 && roster < LegacyCitizenCount)
            return ResidentNames[roster];
        if (roster < 0 || roster >= InitialCitizenCount)
            return L"여행자";
        static const wchar_t* families[] = {L"하르덴",
                                            L"베르크",
                                            L"라온",
                                            L"에델",
                                            L"모렌",
                                            L"실바",
                                            L"로웬",
                                            L"카엘",
                                            L"벨른",
                                            L"아렌",
                                            L"노르",
                                            L"세온",
                                            L"다온",
                                            L"리오",
                                            L"페른"};
        static const wchar_t* given[] = {L"안",
                                         L"루",
                                         L"린",
                                         L"테오",
                                         L"미아",
                                         L"에르",
                                         L"나엘",
                                         L"비오",
                                         L"이안",
                                         L"하나",
                                         L"유엘",
                                         L"로이"};
        const int generated = roster - LegacyCitizenCount;
        return std::wstring(families[generated / 12]) + L" " + given[generated % 12];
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
        return TownDefinitions.at(static_cast<std::size_t>(town)).price +
               (towns.at(static_cast<std::size_t>(town)).stock < 12 ? 1 : 0);
    }

    int SettlementWorld::TradingTown(const Citizen& citizen, bool buy, int excluded) const
    {
        int result = -1;
        float best = -1e9f;
        for (int town = 0; town < TownCount; ++town)
        {
            const int price = Price(town);
            if (town == excluded ||
                (buy && (towns[town].stock <= 0 || citizen.coins < price ||
                         towns[town].treasury > MoneyLimit - price)) ||
                (!buy && (towns[town].treasury < price || towns[town].stock >= 10000 ||
                          citizen.coins > MoneyLimit - price)))
                continue;
            const float score = (buy ? -float(price) : float(price)) -
                                Distance(citizen.position, Market(town)) * .05f;
            if (score > best)
            {
                best = score;
                result = town;
            }
        }
        return result;
    }

    bool SettlementWorld::Exchange(int town, int& coins, int& goods, bool buy, int price)
    {
        if (town < 0 || town >= TownCount || price < 1 || price > MoneyLimit || coins < 0 ||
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
        walkable.assign(SocietyGridSize * SocietyGridSize, 0);
        for (int cy = SocietyGridOrigin / ChunkSize;
             cy < (SocietyGridOrigin + SocietyGridSize) / ChunkSize;
             ++cy)
            for (int cx = SocietyGridOrigin / ChunkSize;
                 cx < (SocietyGridOrigin + SocietyGridSize) / ChunkSize;
                 ++cx)
            {
                const auto chunk = world.GenerateChunk(cx, cy);
                for (int y = 0; y < ChunkSize; ++y)
                    for (int x = 0; x < ChunkSize; ++x)
                        walkable[(cy * ChunkSize + y - SocietyGridOrigin) * SocietyGridSize +
                                 cx * ChunkSize + x - SocietyGridOrigin] =
                            chunk.tiles[y * ChunkSize + x].prop == Prop::None;
            }
        for (const auto& home : homes)
        {
            const int cell = Cell(LotPosition(home.town, home.lot));
            if (cell >= 0)
                walkable[cell] = 0;
        }
        for (auto& citizen : citizens)
        {
            citizen.route.clear();
            citizen.waypoint = 0;
        }
        terrainReady = true;
        PerformanceLog::Get().Event("society_navigation grid=" + std::to_string(SocietyGridSize) +
                                    " chunk_size=" + std::to_string(ChunkSize));
    }

    void SettlementWorld::AddResidents(int first, int end)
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
        const Profession newRoles[] = {Profession::Keeper,
                                       Profession::Hunter,
                                       Profession::Merchant,
                                       Profession::Raider,
                                       Profession::Scholar,
                                       Profession::Guard};
        for (int i = first; i < end; ++i)
        {
            Citizen c;
            c.rosterId = i;
            if (i < LegacyCitizenCount)
                c.home = i < 12 ? (i < 7 ? 0 : 1) : 2 + (i - 12) / 6;
            else
            {
                int remaining = i - LegacyCitizenCount;
                for (int town = 0; town < TownCount; ++town)
                {
                    const int original = town == 0 ? 7 : town == 1 ? 5 : 6;
                    const int addition = ResidentsPerTown - original;
                    if (remaining < addition)
                    {
                        c.home = town;
                        break;
                    }
                    remaining -= addition;
                }
            }
            c.profession = i < 12 ? roles[i] : newRoles[(i - 12) % 6];
            c.position = Center(c.home);
            c.position.x = TownCenter - 1 + float(i % 3) * 1.5f;
            c.position.y = TownCenter - 1 + float(i % 2) * 2;
            c.destination = c.position;
            c.decision = float(i % 12) * .17f;
            if (c.profession == Profession::Raider)
            {
                c.weights = {{.15f, i == 4 ? .95f : .8f, .4f, .05f}};
                if (i < 12)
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
            c.destination = c.position;
            c.migrationCooldown = 45 + float(i % 30);
            c.informationTimer = float(i % 6);
            citizens.push_back(c);
        }
    }

    void SettlementWorld::Initialize(PrototypeWorld& world)
    {
        if (citizens.empty())
        {
            AddResidents(0, InitialCitizenCount);
            PerformanceLog::Get().Event(
                "society initialized citizens=" + std::to_string(InitialCitizenCount) +
                " villages=" + std::to_string(TownCount) + " region=" +
                std::to_string(SocietyGridSize) + "x" + std::to_string(SocietyGridSize));
        }
        // One independent citizen per real LifeRecord, never recreate a slain heir.
        while (heirsCreated < world.echoes.size())
        {
            const auto& echo = world.echoes[heirsCreated];
            Citizen c;
            c.heir = int(heirsCreated++);
            c.home = int(c.heir % TownCount);
            c.position = Center(c.home);
            // Do not appear on top of the newly respawned player.
            c.position.x -= 1;
            c.position.y -= 5;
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
        EnsureHomes();
        if (!terrainReady)
            PrepareTerrain(world);
        while (actorsCreated < citizens.size())
        {
            auto& c = citizens[actorsCreated];
            if (c.decisions == 0 && c.health > 0 && c.house >= 0)
            {
                c.position = HomeDoor(c);
                c.destination = c.position;
            }
            int cell = Cell(c.position);
            if (c.health > 0 && (cell < 0 || !walkable[cell]))
                c.position = Center(c.home);
            const int destination = Cell(c.destination);
            if (destination < 0 || !walkable[destination])
            {
                c.destination = Center(c.home);
                c.route.clear();
                c.waypoint = 0;
            }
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
        pathBudget = 4;
        TickCommunication(world, dt);
        playerAttackTimer = (std::max)(0.f, playerAttackTimer - dt);
        for (auto& stock : wildlife)
            stock = (std::min)(12.f, stock + dt * .12f);
        logTimer += dt;
        if (logTimer >= 10)
        {
            logTimer = 0;
            PerformanceLog::Get().Event(
                "society_snapshot time=" + std::to_string(world.clock) + " living=" +
                std::to_string(Living()) + " events=" + std::to_string(history.size()) +
                " homes=" + std::to_string(homes.size()) + " news=" + std::to_string(news.size()) +
                " letters=" + std::to_string(letters.size()) + " decisions_total=" +
                std::to_string(choicesMade) + " paths_total=" + std::to_string(pathsBuilt));
            for (std::size_t i = 0; i < citizens.size(); ++i)
            {
                const auto& c = citizens[i];
                PerformanceLog::Get().Event(
                    "citizen id=" + std::to_string(i) + " activity=" +
                    std::to_string(int(c.activity)) + " health=" + std::to_string(c.health) +
                    " coins=" + std::to_string(c.coins) + " goods=" + std::to_string(c.goods) +
                    " insight=" + std::to_string(c.insight) + " crime=" + std::to_string(c.crime) +
                    " home=" + std::to_string(c.home) + " house=" + std::to_string(c.house) +
                    " moving_to=" + std::to_string(c.moveTown) +
                    " letter=" + std::to_string(c.letter));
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
        destination.Normalize();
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
            CancelJourney(world, index);
            SetActivity(c, Activity::Rest, HomeDoor(c));
            return;
        }
        if (c.activity == Activity::DeliverMail || c.activity == Activity::Migrate)
            return;
        if (PlanMigration(world, index) || TakeLetter(world, index))
            return;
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
            auto patrol = Center(c.home);
            patrol.x += (random % 2 ? 2 : -2);
            patrol.y += float((random / 2) % 5) - 2;
            SetActivity(c, c.health < c.maximumHealth ? Activity::Rest : Activity::Patrol, patrol);
            return;
        }
        if (c.goods > 0 && c.profession != Profession::Raider)
        {
            const int tradeTown = TradingTown(c, false);
            const int town =
                c.profession == Profession::Merchant && tradeTown >= 0 ? tradeTown : c.home;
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
        {
            const int tradeTown = TradingTown(c, c.goods == 0);
            SetActivity(c,
                        Activity::Trade,
                        Market(c.profession == Profession::Merchant && tradeTown >= 0 ? tradeTown
                                                                                      : c.home));
        }
        else if (learn > hunt)
            SetActivity(c, Activity::Study, Shrine(c.home));
        else
            SetActivity(c, Activity::Hunt, HuntingSite(int(random % 3)), int(random % 3));
    }

    void SettlementWorld::Move(Citizen& c, float dt)
    {
        if (Distance(c.position, c.destination) < .12f)
            return;
        c.repath = (std::max)(0.f, c.repath - dt);
        if (c.waypoint >= c.route.size())
        {
            if (pathBudget <= 0 || c.repath > 0)
                return;
            --pathBudget;
            c.repath = 1;
            ++pathsBuilt;
            const int start = Cell(c.position), goal = Cell(c.destination);
            if (start < 0 || goal < 0 || !walkable[start] || !walkable[goal])
                return;
            // Sparse A*: do not allocate/clear a world-sized stack array per NPC path.
            std::unordered_map<int, std::pair<int, int>> previous;
            previous[start] = {start, 0};
            auto estimate = [goal](int cell)
            {
                return std::abs(cell % SocietyGridSize - goal % SocietyGridSize) +
                       std::abs(cell / SocietyGridSize - goal / SocietyGridSize);
            };
            using Entry = std::tuple<int, int, int>;
            std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> frontier;
            frontier.push({estimate(start), estimate(start), start});
            int expanded = 0;
            bool reached = false;
            while (!frontier.empty() && ++expanded <= 8000)
            {
                const int current = std::get<2>(frontier.top());
                frontier.pop();
                if (current == goal)
                {
                    reached = true;
                    break;
                }
                for (int offset : {-1, 1, -SocietyGridSize, SocietyGridSize})
                {
                    const int next = current + offset;
                    if (next < 0 || next >= SocietyGridSize * SocietyGridSize ||
                        (offset == -1 && current % SocietyGridSize == 0) ||
                        (offset == 1 && current % SocietyGridSize == SocietyGridSize - 1) ||
                        !walkable[next])
                        continue;
                    const int cost = previous.at(current).second + 1;
                    const auto found = previous.find(next);
                    if (found != previous.end() && found->second.second <= cost)
                        continue;
                    previous[next] = {current, cost};
                    frontier.push({cost + estimate(next), estimate(next), next});
                }
            }
            c.route.clear();
            c.waypoint = 0;
            if (!reached || pathsBuilt % 32 == 0)
                PerformanceLog::Get().Event("society_path expanded=" + std::to_string(expanded) +
                                            " found=" + std::to_string(reached) +
                                            " budget_left=" + std::to_string(pathBudget));
            if (!reached)
                return;
            for (int cell = goal; cell != start; cell = previous.at(cell).first)
                c.route.push_back(TileCenter(cell));
            c.route.push_back(TileCenter(start));
            std::reverse(c.route.begin(), c.route.end());
            c.repath = 0;
        }
        float remaining = dt * (c.profession == Profession::Raider ? 1.65f : 1.3f);
        while (remaining > 0 && c.waypoint < c.route.size())
        {
            const auto target = c.route[c.waypoint];
            const float distance = Distance(c.position, target);
            const float step = (std::min)(distance, remaining);
            if (distance > .0001f)
            {
                c.position.x +=
                    (float(target.cx - c.position.cx) * ChunkSize + target.x - c.position.x) /
                    distance * step;
                c.position.y +=
                    (float(target.cy - c.position.cy) * ChunkSize + target.y - c.position.y) /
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
            if (world.Player().health <= 0)
                Record(world, SocietyEvent::Death, attacker, -1, 0, citizens[attacker].home);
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
            CancelJourney(world, std::size_t(victim));
            target.route.clear();
            Record(world, SocietyEvent::Death, attacker, victim, taken, target.home);
            if (speaker == victim)
                world.CloseDialogue();
        }
        else
        {
            CancelJourney(world, std::size_t(victim));
            SetActivity(target,
                        Activity::Raid,
                        attacker < 0 ? world.Player().WorldPosition() : citizens[attacker].position,
                        attacker < 0 ? -2 : attacker);
        }
    }

    void SettlementWorld::UpdateCitizen(PrototypeWorld& world, std::size_t index, float dt)
    {
        auto& c = citizens[index];
        if (c.health <= 0)
            return;
        c.hunger = Clamp(c.hunger + dt * .16f, 100);
        c.attack = (std::max)(0.f, c.attack - dt);
        c.migrationCooldown = (std::max)(0.f, c.migrationCooldown - dt);
        if ((c.activity == Activity::Migrate || c.activity == Activity::DeliverMail) &&
            (c.health < c.maximumHealth * .4f || c.hunger > 65))
        {
            CancelJourney(world, index);
            SetActivity(c, Activity::Rest, HomeDoor(c));
        }
        c.decision -= dt;
        if (c.decision <= 0 && (c.activity == Activity::Patrol ||
                                (c.activity != Activity::Raid && c.activity != Activity::Migrate &&
                                 c.activity != Activity::DeliverMail &&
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
            if (!InSociety(target) || Distance(target, c.position) > 20 ||
                c.health < c.maximumHealth * .25f)
            {
                SetActivity(c, Activity::Rest, HomeDoor(c));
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
        if (c.activity == Activity::Migrate)
        {
            FinishMigration(world, index);
        }
        else if (c.activity == Activity::DeliverMail && c.work >= 2)
        {
            if (c.letter >= 0 && c.letter < int(letters.size()))
            {
                auto& mail = letters[c.letter];
                if (mail.state == MailState::Carried && mail.carrier == int(index) &&
                    TownAt(c.position) == mail.to)
                {
                    mail.state = MailState::Delivered;
                    mail.completed = world.clock;
                    const int origin = news[mail.news].town;
                    towns[mail.to].knownNews[origin] =
                        (std::max)(towns[mail.to].knownNews[origin], mail.news);
                    LearnNews(world, int(index), mail.news, -1);
                    Record(world, SocietyEvent::MailDelivered, int(index), -1, c.letter, mail.to);
                }
            }
            c.letter = -1;
            SetActivity(c, Activity::Rest, HomeDoor(c));
        }
        else if (c.activity == Activity::Rest)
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
                const bool buy = c.profession == Profession::Merchant && c.goods == 0;
                const int price = Price(town);
                traded = Exchange(town, c.coins, c.goods, buy, price);
                if (traded)
                    Record(world, SocietyEvent::Trade, int(index), -1, buy ? -price : price, town);
            }
            const int alternative = TradingTown(c, false, town);
            if (!traded && c.goods > 0 && alternative >= 0)
                SetActivity(c, Activity::Trade, Market(alternative));
            else if (!traded && c.goods == 0)
                SetActivity(c, Activity::Hunt, HuntingSite(int(index % 3)), int(index % 3));
            else
                Decide(world, index);
        }
        else if (c.activity == Activity::Study && c.work >= 6)
        {
            c.insight = Clamp(c.insight + 3, 100);
            if (Distance(c.position, StudySite()) < 2.5f)
                c.clues |= 1u; // Only a first-hand visit establishes the ruin symbol.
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
