#pragma once

#include "WorldPosition.h"

namespace prototype
{
    enum class AttackKind
    {
        Melee,
        Ranged
    };

    // Presentation only. The attack still resolves at its gameplay event.
    struct AttackMotion
    {
        AttackKind kind = AttackKind::Melee;
        double started = -1;
        float duration = 0;
        float aimX = 0, aimY = 0;

        void Begin(AttackKind type, double now, Position from, Position to, float seconds)
        {
            kind = type;
            started = now;
            duration = seconds;
            aimX = float(to.cx - from.cx) * ChunkSize + to.x - from.x;
            aimY = float(to.cy - from.cy) * ChunkSize + to.y - from.y;
        }

        bool Active(double now) const
        {
            return duration > 0 && now >= started && now - started < duration;
        }
    };
}
