#pragma once

#include "Actor.h"

namespace prototype
{
    enum class DropKind
    {
        Soul,
        Weapon,
        Healing,
        Magnet
    };

    class LootActor : public Actor
    {
    public:
        DropKind kind = DropKind::Soul;
        int value = 1;

        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;
    };
}
