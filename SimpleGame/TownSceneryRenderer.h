#pragma once

#include "SceneCanvas.h"
#include "WorldActors.h"

namespace prototype
{
    // Theme-specific scenery uses the existing cached primitives and scene-owned actors.
    class TownSceneryRenderer
    {
      public:
        TownSceneryRenderer(SceneCanvas& canvas, float zoom, float time);
        void Draw(const SceneryActor& actor, Vec2 origin);

      private:
        SceneCanvas& canvas;
        float zoom, time;
        Vec2 Point(Vec2 origin, float x, float y, float height = 0) const;
        void Fence(const SceneryActor& actor, Vec2 origin);
        void Gate(const SceneryActor& actor, Vec2 origin);
        void Landmark(int town, Vec2 origin);
        void Detail(const SceneryActor& actor, Vec2 origin);
    };
}
