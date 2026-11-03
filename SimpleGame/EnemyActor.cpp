#include "EnemyActor.h"
#include "PrototypeWorld.h"

namespace prototype
{
    UpdatePhase EnemyActor::Phase() const
    {
        return UpdatePhase::Enemy;
    }

    void EnemyActor::Update(const ActorUpdateContext& context)
    {
        UpdateBrain(context);
    }

    void EnemyActor::TakeDamage(PrototypeWorld& world, float amount)
    {
        if (health <= 0 || !world.Scene().Enabled(Id()))
            return;
        health -= amount;
        flash = .15f;
        if (health <= 0)
        {
            world.combat.Defeat(world, *this);
            world.Scene().Destroy(Id());
        }
    }

}
