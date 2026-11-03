#include "SettlementWorld.h"
#include "PerformanceLog.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <tuple>
#include <unordered_map>

namespace prototype
{
    bool SettlementWorld::CanStand(Position position, float radius) const
    {
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x)
            {
                auto sample = position;
                sample.x += x * radius;
                sample.y += y * radius;
                sample.Normalize();
                const int cell = NavigationCell(sample);
                if (cell < 0 || cell >= int(walkable.size()) || !walkable[cell])
                    return false;
            }
        return true;
    }

    bool SettlementWorld::CanSee(Position from, Position to) const
    {
        const float distance = Distance(from, to);
        if (distance > 32)
            return false;
        const int steps = (std::max)(1, int(std::ceil(distance / .2f)));
        const float dx = float(to.cx - from.cx) * ChunkSize + to.x - from.x;
        const float dy = float(to.cy - from.cy) * ChunkSize + to.y - from.y;
        for (int i = 1; i <= steps; ++i)
        {
            auto p = from;
            p.x += dx * float(i) / steps;
            p.y += dy * float(i) / steps;
            p.Normalize();
            if (!CanStand(p, .05f))
                return false;
        }
        return true;
    }

    bool SettlementWorld::PlanPath(Position from,
                                   Position to,
                                   std::vector<Position>& route,
                                   bool monster)
    {
        auto& budget = monster ? monsterPathBudget : pathBudget;
        if (budget <= 0)
            return false;
        --budget;
        ++pathsBuilt;
        const int start = NavigationCell(from), goal = NavigationCell(to);
        const auto passable = [&](int cell)
        {
            return cell >= 0 && cell < int(walkable.size()) && walkable[cell] &&
                   (!monster || TownAt(NavigationPosition(cell)) < 0);
        };
        if (!passable(start) || !passable(goal))
            return false;
        const auto estimate = [goal](int cell)
        {
            return std::abs(cell % SocietyGridSize - goal % SocietyGridSize) +
                   std::abs(cell / SocietyGridSize - goal / SocietyGridSize);
        };
        std::unordered_map<int, std::pair<int, int>> previous;
        previous[start] = {start, 0};
        using Entry = std::tuple<int, int, int>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> frontier;
        frontier.push({estimate(start), 0, start});
        int expanded = 0;
        bool reached = false;
        while (!frontier.empty() && expanded < (monster ? 2000 : 8000))
        {
            const auto item = frontier.top();
            frontier.pop();
            const int current = std::get<2>(item);
            if (previous.at(current).second != std::get<1>(item))
                continue;
            ++expanded;
            if (current == goal)
            {
                reached = true;
                break;
            }
            for (int offset : {-1, 1, -SocietyGridSize, SocietyGridSize})
            {
                const int next = current + offset;
                if ((offset == -1 && current % SocietyGridSize == 0) ||
                    (offset == 1 && current % SocietyGridSize == SocietyGridSize - 1) ||
                    !passable(next))
                    continue;
                const int cost = previous.at(current).second + 1;
                const auto found = previous.find(next);
                if (found != previous.end() && found->second.second <= cost)
                    continue;
                previous[next] = {current, cost};
                frontier.push({cost + estimate(next), cost, next});
            }
        }
        route.clear();
        if (reached)
        {
            for (int cell = goal; cell != start; cell = previous.at(cell).first)
                route.push_back(NavigationPosition(cell));
            route.push_back(NavigationPosition(start));
            std::reverse(route.begin(), route.end());
            if (route.size() > 1)
                route.erase(
                    route.begin()); // No backtracking to the current tile center on a repath.
        }
        if (!reached || pathsBuilt % 32 == 0)
            PerformanceLog::Get().Event("society_path monster=" + std::to_string(monster) +
                                        " expanded=" + std::to_string(expanded) +
                                        " found=" + std::to_string(reached) +
                                        " budget_left=" + std::to_string(budget));
        return reached;
    }
}
