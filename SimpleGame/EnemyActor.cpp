#include "EnemyActor.h"
#include "PrototypeWorld.h"

namespace prototype
{
    const EnemyProfile& EnemyActor::Profile() const
    {
        static constexpr EnemyProfile profiles[] = {
            {L"잿빛 신도", 1, 32, 8, 2.45f, 1.25f, .32f, .72f, 9, 1, 0},
            {L"잿빛 돌격 신도", 2, 46, 7, 2.7f, 1.45f, .42f, .9f, 12, 1.15f, 0},
            {L"잿빛 정예 신도", 3, 72, 7, 1.8f, 1.65f, .52f, 1.05f, 17, 1.4f, 0},
            {L"잔불 술사", 5, 36, 10, 1.95f, 6.5f, .46f, 1.05f, 8, .48f, 8.5f},
        };
        static constexpr EnemyProfile bossProfile{
            L"재 먹는 사냥개 그라브", 0, 620, 10, 1.55f, 4.8f, .9f, 2.f, 28, 2.2f, 0};
        static_assert(sizeof(profiles) / sizeof(profiles[0]) == int(EnemySpecies::Count));
        return boss ? bossProfile : profiles[static_cast<int>(species)];
    }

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
