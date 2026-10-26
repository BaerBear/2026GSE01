#pragma once

#include <cstdint>

namespace prototype
{
    constexpr int ChunkSize = 16;
    constexpr int ChunkRadius = 3;
    constexpr int RegionChunkRadius = 2;
    constexpr int RegionGridSize = (RegionChunkRadius * 2 + 1) * ChunkSize;
    constexpr int RegionGridOrigin = -RegionChunkRadius * ChunkSize;
    constexpr float PlayerWalkSpeed = 2.1f;
    constexpr float PlayerRunSpeed = 3.8f;
    constexpr int TownSize = 64;
    constexpr int HomeGridWidth = 20;
    constexpr int HomeLotSpacing = 3;
    constexpr int TownTravelGap = 42; // 20 seconds at PlayerWalkSpeed, edge to edge.
    constexpr int TownPitch = TownSize + TownTravelGap;
    constexpr int SocietyGridOrigin = -160;
    constexpr int SocietyGridSize = 336;
    constexpr int RoadLower = ChunkSize / 2 - 1;
    constexpr int RoadUpper = ChunkSize / 2;
    constexpr float TownCenter = RoadUpper + .5f;
    constexpr float TileHalfWidth = 32;
    constexpr float TileHalfHeight = 16;
    constexpr std::int64_t WorldLimit = 1000000000000LL;

    struct Position
    {
        std::int64_t cx = 0, cy = 0;
        float x = TownCenter - 1, y = TownCenter + 1;
        void Normalize();
    };

    Position Place(std::int64_t cx, std::int64_t cy, float x, float y);
    float Distance(const Position& a, const Position& b);
    std::uint64_t WorldHash(std::int64_t x, std::int64_t y);
}
