#include "SettlementWorld.h"
#include "PrototypeWorld.h"
#include "PerformanceLog.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace prototype
{
    namespace
    {
        static_assert(HomeGridWidth * HomeGridWidth == SettlementWorld::HouseLotCount,
                      "Housing grid and persistent candidate IDs must agree");
        constexpr int Sites[SettlementWorld::TownCount][2] = {
            {0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, 1}};

        double X(const Position& p)
        {
            return double(p.cx) * ChunkSize + p.x;
        }

        double Y(const Position& p)
        {
            return double(p.cy) * ChunkSize + p.y;
        }

        const std::vector<int>& HousingLots(int town)
        {
            // Stable, center-out allocation leaves a clear square and connected street lanes.
            static const auto ordered = []
            {
                std::array<std::vector<int>, SettlementWorld::TownCount> result;
                for (int district = 0; district < SettlementWorld::TownCount; ++district)
                {
                    const auto center = SettlementWorld::Center(district);
                    for (int lot = 0; lot < SettlementWorld::HouseLotCount; ++lot)
                    {
                        const auto p = SettlementWorld::LotPosition(district, lot);
                        if (!SettlementWorld::IsRoad(p) && Distance(p, center) >= 8 &&
                            Distance(p, SettlementWorld::Landmark(district)) >= 3.5f &&
                            Distance(p, LevelOne::Altar()) >= 4)
                            result[district].push_back(lot);
                    }
                    std::stable_sort(
                        result[district].begin(),
                        result[district].end(),
                        [center, district](int a, int b)
                        {
                            return Distance(SettlementWorld::LotPosition(district, a), center) <
                                   Distance(SettlementWorld::LotPosition(district, b), center);
                        });
                }
                return result;
            }();
            return ordered[town];
        }
    }

    Position SettlementWorld::Origin(int town)
    {
        const float offset = float(RoadUpper - TownSize / 2);
        auto p = Place(0,
                       0,
                       float(Sites[town][0] * TownPitch) + offset,
                       float(Sites[town][1] * TownPitch) + offset);
        p.Normalize();
        return p;
    }

    Position SettlementWorld::Center(int town)
    {
        auto p = Origin(town);
        p.x += TownSize * .5f + .5f;
        p.y += TownSize * .5f + .5f;
        p.Normalize();
        return p;
    }

    int SettlementWorld::TownAt(const Position& p)
    {
        for (int town = 0; town < TownCount; ++town)
        {
            const auto origin = Origin(town);
            const double x = X(p) - X(origin), y = Y(p) - Y(origin);
            if (x >= 0 && y >= 0 && x < TownSize && y < TownSize)
                return town;
        }
        return -1;
    }

    bool SettlementWorld::InSociety(const Position& p)
    {
        return X(p) >= SocietyGridOrigin && Y(p) >= SocietyGridOrigin &&
               X(p) < SocietyGridOrigin + SocietyGridSize &&
               Y(p) < SocietyGridOrigin + SocietyGridSize;
    }

    int SettlementWorld::NavigationCell(Position p)
    {
        if (!InSociety(p))
            return -1;
        return (int(std::floor(Y(p))) - SocietyGridOrigin) * SocietyGridSize +
               int(std::floor(X(p))) - SocietyGridOrigin;
    }

    Position SettlementWorld::NavigationPosition(int cell)
    {
        auto p = Place(0,
                       0,
                       float(cell % SocietyGridSize + SocietyGridOrigin) + .5f,
                       float(cell / SocietyGridSize + SocietyGridOrigin) + .5f);
        p.Normalize();
        return p;
    }

    bool SettlementWorld::IsRoad(const Position& p)
    {
        // Chunk crossings remain connected; broad avenues join neighboring villages.
        const int x = int(std::floor(X(p))), y = int(std::floor(Y(p)));
        const int lx = (x % ChunkSize + ChunkSize) % ChunkSize;
        const int ly = (y % ChunkSize + ChunkSize) % ChunkSize;
        if (lx == RoadLower || lx == RoadUpper || ly == RoadLower || ly == RoadUpper)
            return true;
        for (int town = 0; town < TownCount; ++town)
        {
            const auto center = Center(town);
            if (std::abs(X(p) - X(center)) <= 1 || std::abs(Y(p) - Y(center)) <= 1)
                return true;
        }
        return false;
    }

    Position SettlementWorld::Landmark(int town)
    {
        auto p = Center(town);
        p.x += 4;
        p.y -= 4;
        p.Normalize();
        return p;
    }

    Position SettlementWorld::LotPosition(int town, int lot)
    {
        auto p = Origin(town);
        // Keep all 400 stable candidate IDs; compact their spacing inside the smaller boundary.
        const int cell = lot * 137 % HouseLotCount;
        const float inset = (TownSize - (HomeGridWidth - 1) * HomeLotSpacing) * .5f;
        p.x += inset + (cell % HomeGridWidth) * HomeLotSpacing;
        p.y += inset + (cell / HomeGridWidth) * HomeLotSpacing;
        p.Normalize();
        return p;
    }

    Position SettlementWorld::HomeDoor(const Citizen& citizen) const
    {
        if (citizen.house < 0 || citizen.house >= int(homes.size()))
            return Center(citizen.home);
        auto p = LotPosition(homes[citizen.house].town, homes[citizen.house].lot);
        p.y += 1;
        p.Normalize();
        return p;
    }

    int SettlementWorld::AllocateHome(int owner, int town)
    {
        std::set<int> used;
        for (std::size_t i = 0; i < homes.size(); ++i)
        {
            auto& house = homes[i];
            if (house.town != town)
                continue;
            if (house.owner == -1)
            {
                house.owner = owner;
                return int(i);
            }
            used.insert(house.lot);
        }
        for (int lot : HousingLots(town))
        {
            if (used.count(lot))
                continue;
            homes.push_back({town, lot, owner});
            PerformanceLog::Get().Event("home_assigned owner=" + std::to_string(owner) + " town=" +
                                        std::to_string(town) + " lot=" + std::to_string(lot));
            terrainReady = false;
            return int(homes.size() - 1);
        }
        return -1; // A full district refuses immigration rather than sharing an owned house.
    }

    bool SettlementWorld::CompactHomes()
    {
        auto relocated = homes;
        std::array<std::size_t, TownCount> next{};
        for (auto& home : relocated)
        {
            const auto& available = HousingLots(home.town);
            if (next[home.town] >= available.size())
                return false; // Never discard an owned or historical vacant house to fit the map.
            home.lot = available[next[home.town]++];
        }
        homes = std::move(relocated);
        terrainReady = false;
        PerformanceLog::Get().Event("town_layout_compacted size=" + std::to_string(TownSize) +
                                    " spacing=" + std::to_string(HomeLotSpacing) +
                                    " houses=" + std::to_string(homes.size()));
        return true;
    }

    void SettlementWorld::EnsureHomes()
    {
        for (std::size_t i = 0; i < citizens.size(); ++i)
        {
            auto& citizen = citizens[i];
            if (citizen.house >= 0)
                continue;
            citizen.house = AllocateHome(int(i), citizen.home);
            // Successors can settle in another one of the seven districts if plots fill up.
            for (int town = 0; citizen.house < 0 && town < TownCount; ++town)
            {
                citizen.house = AllocateHome(int(i), town);
                if (citizen.house >= 0)
                    citizen.home = town;
            }
        }
    }
}
