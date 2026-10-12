#include "LevelOne.h"
#include "PrototypeWorld.h"
#include <algorithm>

namespace prototype
{
    void LevelOne::Hurt(PrototypeWorld& world, float amount)
    {
        if (invulnerable > 0 || Distance(world.Player().WorldPosition(), Camp()) < 3.3f ||
            SettlementWorld::TownAt(world.Player().WorldPosition()) >= 0)
            return;
        world.Player().health = (std::max)(0.f, world.Player().health - amount);
        invulnerable = .75f;
    }

    void LevelOne::GainExperience(PrototypeWorld& world, int amount)
    {
        if (level >= 30)
            return;
        experience += amount;
        while (level < 30 && experience >= ExperienceNeeded())
        {
            experience -= ExperienceNeeded();
            ++level;
            world.Player().health = (std::min)(MaximumHealth(), world.Player().health + 20);
            world.notice = L"레벨 상승! 공격력·최대 체력 증가 / 발사 간격 감소";
        }
        if (level == 30)
            experience = 0;
    }
}
