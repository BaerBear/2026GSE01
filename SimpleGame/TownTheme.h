#pragma once

namespace prototype
{
    struct TownRgb
    {
        int r, g, b;
    };

    enum class SurfaceStyle
    {
        Wilderness,
        Earth,
        Straw,
        Moss,
        Ash,
        Flagstone,
        RedGravel,
        Boardwalk,
        Water
    };

    enum class BorderStyle
    {
        Timber,
        Stone,
        Rope
    };

    struct TownTheme
    {
        const wchar_t* description;
        SurfaceStyle surface;
        BorderStyle border;
        TownRgb ground, road, boundary, roof, wall, accent;
    };

    // Authored appearance only; no game state or rendering resources are stored here.
    const TownTheme& GetTownTheme(int town);
}
