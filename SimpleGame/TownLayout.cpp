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
    }

    Position SettlementWorld::Origin(int town)
    {
        auto p = Place(
            0, 0, float(Sites[town][0] * TownPitch - 32), float(Sites[town][1] * TownPitch - 32));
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
        // Coprime stride spreads the first thirty homes over the entire district.
        const int cell = lot * 137 % HouseLotCount;
        p.x += 2.5f + (cell % 20) * 4;
        p.y += 2.5f + (cell / 20) * 4;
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
        for (int lot = 0; lot < HouseLotCount; ++lot)
        {
            if (used.count(lot))
                continue;
            const auto p = LotPosition(town, lot);
            if (IsRoad(p) || Distance(p, Center(town)) < 10 || Distance(p, Landmark(town)) < 5 ||
                Distance(p, LevelOne::Altar()) < 4)
                continue;
            homes.push_back({town, lot, owner});
            PerformanceLog::Get().Event("home_assigned owner=" + std::to_string(owner) + " town=" +
                                        std::to_string(town) + " lot=" + std::to_string(lot));
            terrainReady = false;
            return int(homes.size() - 1);
        }
        return -1; // A full district refuses immigration rather than sharing an owned house.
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
