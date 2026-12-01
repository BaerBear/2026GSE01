#pragma once

#include "Actor.h"

namespace prototype
{
    enum class DropKind
    {
        Soul,
        Weapon,
        Healing,
        Magnet,
        Relic
    };

    enum class RelicKind
    {
        Volley,
        Piercing,
        Blast,
        Count
    };

    class LootActor : public Actor
    {
    public:
        DropKind kind = DropKind::Soul;
        int value = 1;
        RelicKind relic = RelicKind::Volley;

        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;
    };
}
