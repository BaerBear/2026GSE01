#pragma once

namespace prototype
{
    class PrototypeWorld;

    // Frame input/services passed to every actor; actors do not keep dangling world pointers.
    struct ActorUpdateContext
    {
        float dt = 0;
        PrototypeWorld* world = nullptr;
        float screenX = 0;
        float screenY = 0;
        bool running = false;
        bool resting = false;
        bool playerActive = true;
    };

    enum class UpdatePhase
    {
        Scene,
        Player,
        Enemy,
        Projectile,
        Loot,
        Ambient
    };
}
