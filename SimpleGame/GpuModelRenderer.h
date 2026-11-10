#pragma once
#include "ModelSkinning.h"
#include "Actor.h"
#include "AttackMotion.h"
#include "SceneCanvas.h"
#include <memory>

namespace prototype
{
    // One immutable combined mesh per appearance, one sampled common rig per visible actor.
    class GpuModelRenderer
    {
    public:
        GpuModelRenderer();
        ~GpuModelRenderer();
        bool Initialize();
        void Shutdown();
        void ClearCache(); // Call only after flushing SceneCanvas and while the GL context exists.
        bool Ready() const;
        bool Draw(SceneCanvas& canvas,
                  const ArtAppearance& appearance,
                  ActorId id,
                  Position position,
                  Vec2 feet,
                  float zoom,
                  double seconds,
                  float size = 1,
                  bool flash = false,
                  const AttackMotion* attack = nullptr);

    private:
        struct State;
        std::unique_ptr<State> state;
    };
}
