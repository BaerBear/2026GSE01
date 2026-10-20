#pragma once

#include "Actor.h"
#include "PlayerActor.h"
#include "TownTheme.h"

namespace prototype
{

    enum class SceneryKind
    {
        Ground,
        Tree,
        Rock,
        Ruin,
        Fire,
        Grave,
        Guide,
        Echo,
        Altar,
        Camp,
        House,
        Market,
        Shrine,
        HuntingGround,
        Soul,
        Fence,
        Gate,
        TownLandmark,
        TownDetail,
        Water
    };

    class SceneryActor : public Actor
    {
      public:
        SceneryKind kind = SceneryKind::Ground;
        float tone = 1;
        bool road = false;
        int town = -1;
        SurfaceStyle surface = SurfaceStyle::Wilderness;
        bool boundary = false;
        std::uint64_t variation = 0;
        std::size_t record = 0;
    };

    enum class ScreenLayer
    {
        Atmosphere,
        Interface
    };

    class ScreenActor : public Actor
    {
      public:
        ScreenLayer layer = ScreenLayer::Interface;
    };
}
