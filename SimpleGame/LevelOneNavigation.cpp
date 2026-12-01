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

    EnemyActor* LevelOne::NearestEnemy(const PrototypeWorld& world, float range)
    {
        EnemyActor* target = nullptr;
        for (auto& enemy : enemies)
        {
            const float distance = Distance(world.Player().WorldPosition(), enemy.WorldPosition());
            if (world.Scene().Enabled(enemy.Id()) && enemy.health > 0 && distance <= range &&
                Visible(world, world.Player().WorldPosition(), enemy.WorldPosition()))
            {
                range = distance;
                target = &enemy;
            }
        }
        return target;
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

}
