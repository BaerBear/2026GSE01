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

    struct Enemy : Actor
    {
        Position strike;
        bool boss = false;
        float health = 32;
        float maximumHealth = 32;
        float cooldown = 1;
        float warning = 0;
        float flash = 0;
    };

    struct Projectile : Actor
    {
        float dx = 0;
        float dy = 0;
        float remaining = 0;
        float damage = 0;
    };

    struct Loot : Actor
    {
        DropKind kind = DropKind::Soul;
        int value = 1;
    };
}
