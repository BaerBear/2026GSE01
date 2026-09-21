#include "WorldPosition.h"
#include <cmath>

namespace prototype
{
    namespace
    {
        std::uint64_t Mix(std::uint64_t v)
        {
            v += 0x9e3779b97f4a7c15ULL;
            v = (v ^ (v >> 30)) * 0xbf58476d1ce4e5b9ULL;
            v = (v ^ (v >> 27)) * 0x94d049bb133111ebULL;
            return v ^ (v >> 31);
        }
    }

    std::uint64_t WorldHash(std::int64_t x, std::int64_t y)
    {
        return Mix(static_cast<std::uint64_t>(x) ^ Mix(static_cast<std::uint64_t>(y)) ^ 2026ULL);
    }

    void Position::Normalize()
    {
        while (x < 0)
        {
            x += ChunkSize;
            --cx;
        }
        while (y < 0)
        {
            y += ChunkSize;
            --cy;
        }
        while (x >= ChunkSize)
        {
            x -= ChunkSize;
            ++cx;
        }
        while (y >= ChunkSize)
        {
            y -= ChunkSize;
            ++cy;
        }
    }

    Position Place(std::int64_t cx, std::int64_t cy, float x, float y)
    {
        Position p;
        p.cx = cx;
        p.cy = cy;
        p.x = x;
        p.y = y;
        return p;
    }

    float Distance(const Position& a, const Position& b)
    {
        double x = double(a.cx - b.cx) * ChunkSize + a.x - b.x;
        double y = double(a.cy - b.cy) * ChunkSize + a.y - b.y;
        return float(std::sqrt(x * x + y * y));
    }
}
