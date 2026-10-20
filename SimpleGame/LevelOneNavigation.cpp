#include "LevelOne.h"
#include "PrototypeWorld.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <istream>
#include <ostream>
#include <queue>

namespace prototype
{
    namespace
    {
        constexpr int GridSize = RegionGridSize;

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

        int Cell(const Position& p, int originX, int originY)
        {
            const int x = int(std::floor(X(p))) - originX;
            const int y = int(std::floor(Y(p))) - originY;
            if (x < 0 || y < 0 || x >= GridSize || y >= GridSize)
                return -1;
            return y * GridSize + x;
        }

        Position Center(int index, int originX, int originY)
        {
            return At(float(index % GridSize + originX) + .5f,
                      float(index / GridSize + originY) + .5f);
        }

    }

    bool LevelOne::Visible(const PrototypeWorld& world, Position from, Position to) const
    {
        float distance = Distance(from, to);
        int steps = (std::max)(1, int(std::ceil(distance / .12f)));
        for (int i = 1; i <= steps; ++i)
        {
            const float t = float(i) / steps;
            if (world.Blocked(At(X(from) + (X(to) - X(from)) * t, Y(from) + (Y(to) - Y(from)) * t)))
                return false;
        }
        return true;
    }

    void LevelOne::Move(const PrototypeWorld& world, Position& p, float dx, float dy) const
    {
        Position candidate = p;
        candidate.x += dx;
        candidate.Normalize();
        if (InRegion(candidate) && world.CanOccupy(candidate))
            p = candidate;
        candidate = p;
        candidate.y += dy;
        candidate.Normalize();
        if (InRegion(candidate) && world.CanOccupy(candidate))
            p = candidate;
    }

    void LevelOne::RestoreActors(const PrototypeWorld& world)
    {
        auto repair = [&world](Position& p)
        {
            if (world.CanOccupy(p))
                return;
            // Dormant actors outside loaded chunks will be repaired when the region is revisited.
            if (!world.chunks.count({p.cx, p.cy}))
                return;
            for (int dy = -4; dy <= 4; ++dy)
                for (int dx = -4; dx <= 4; ++dx)
                {
                    Position candidate =
                        At(std::floor(X(p)) + dx + .5f, std::floor(Y(p)) + dy + .5f);
                    if (Distance(candidate, p) < 3 && world.CanOccupy(candidate))
                    {
                        p = candidate;
                        return;
                    }
                }
        };
        for (auto& enemy : enemies)
        {
            auto position = enemy.WorldPosition();
            repair(position);
            enemy.SetWorldPosition(position);
        }
        for (auto& drop : drops)
        {
            auto position = drop.WorldPosition();
            repair(position);
            drop.SetWorldPosition(position);
        }
    }

    void LevelOne::PrepareNavigation(const PrototypeWorld& world)
    {
        // One shared flood field: all enemies route around obstacles, never through them.
        flow.fill(-1);
        flowOriginX = int(world.Player().WorldPosition().cx) * ChunkSize + RegionGridOrigin;
        flowOriginY = int(world.Player().WorldPosition().cy) * ChunkSize + RegionGridOrigin;
        std::queue<int> frontier;
        int start = Cell(world.Player().WorldPosition(), flowOriginX, flowOriginY);
        if (start >= 0)
        {
            flow[start] = 0;
            frontier.push(start);
        }
        const int offsets[] = {-1, 1, -GridSize, GridSize};
        while (!frontier.empty())
        {
            int current = frontier.front();
            frontier.pop();
            for (int offset : offsets)
            {
                int next = current + offset;
                if (next < 0 || next >= GridSize * GridSize ||
                    (offset == -1 && current % GridSize == 0) ||
                    (offset == 1 && current % GridSize == GridSize - 1) || flow[next] >= 0)
                    continue;
                if (world.CanOccupy(Center(next, flowOriginX, flowOriginY)))
                {
                    flow[next] = flow[current] + 1;
                    frontier.push(next);
                }
            }
        }
    }

    Position LevelOne::ChaseTarget(const PrototypeWorld& world, Position from) const
    {
        const auto target = world.Player().WorldPosition();
        if (Visible(world, from, target))
            return target;
        const int current = Cell(from, flowOriginX, flowOriginY);
        if (current < 0 || flow[current] < 0)
            return from;
        int best = current;
        const int offsets[] = {-1, 1, -GridSize, GridSize};
        for (int offset : offsets)
        {
            const int next = current + offset;
            if (next < 0 || next >= GridSize * GridSize ||
                (offset == -1 && current % GridSize == 0) ||
                (offset == 1 && current % GridSize == GridSize - 1))
                continue;
            if (flow[next] >= 0 && flow[next] < flow[best])
                best = next;
        }
        return Center(best, flowOriginX, flowOriginY);
    }
}
