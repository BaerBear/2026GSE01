#pragma once

#include <cstdint>

namespace prototype
{
    constexpr int ChunkSize = 8;
    constexpr int ChunkRadius = 5;
    constexpr std::int64_t WorldLimit = 1000000000000LL;

    struct Position
    {
        std::int64_t cx = 0, cy = 0;
        float x = 3.5f, y = 5.5f;
        void Normalize();
    };

    Position Place(std::int64_t cx, std::int64_t cy, float x, float y);
    float Distance(const Position& a, const Position& b);
    std::uint64_t WorldHash(std::int64_t x, std::int64_t y);
}
