#pragma once
#include "ArtLibrary.h"
#include "SceneCanvas.h"

namespace prototype
{
    // Compatibility preview for the existing flat, painter-ordered renderer.
    // Decoded meshes are cached; CPU posing/projection emits batched triangle instances.
    void DrawArtAppearance(SceneCanvas& canvas,
                           const ArtAppearance& appearance,
                           Vec2 feet,
                           float zoom,
                           float seconds,
                           bool moving);
}
