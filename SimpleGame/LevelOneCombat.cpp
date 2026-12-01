#include "LevelOne.h"
#include "PrototypeWorld.h"
#include "PerformanceLog.h"
#include <algorithm>

namespace prototype
{
    void LevelOne::Hurt(PrototypeWorld& world, float amount)
    {
        if (invulnerable > 0 || world.deathEffect > 0)
            return;
        world.Player().health = (std::max)(0.f, world.Player().health - amount);
        invulnerable = .75f;
    }

    void LevelOne::GainExperience(PrototypeWorld& world, int amount)
    {
        if (level >= 30 || amount <= 0)
            return;
        const int previousLevel = level;
        experience += amount;
        while (level < 30 && experience >= ExperienceNeeded())
        {
            experience -= ExperienceNeeded();
            ++level;
            ++skills.points;
            world.Player().health = (std::min)(MaximumHealth(), world.Player().health + 8);
        }
        if (level > previousLevel)
        {
            world.notice = L"레벨 " + std::to_wstring(level) + L" · 스킬 포인트 +" +
                           std::to_wstring(level - previousLevel) + L" · U에서 기술 습득/강화";
            PerformanceLog::Get().Event("level_up level=" + std::to_string(level) +
                                        " skill_points=" + std::to_string(skills.points));
        }
        if (level == 30)
            experience = 0;
        MarkDirty();
    }

    void LevelOne::RefreshSkillDiscoveries(PrototypeWorld& world)
    {
        const auto before = skills.discovered;
        if (emberStage >= EmberStage::Ruin)
            skills.discovered |= 1u << int(SkillId::DashShot);
        if (emberStage == EmberStage::Complete)
            skills.discovered |= 1u << int(SkillId::HunterMark);
        if (world.society.ledger >= 2)
            skills.discovered |= 1u << int(SkillId::SoulWave);
        if (before != skills.discovered)
        {
            MarkDirty();
            if (!world.notice.empty())
                world.notice += L" ";
            world.notice += L"새 기술을 발견했습니다. U에서 스킬 포인트로 습득하세요.";
            PerformanceLog::Get().Event("skill_discovered mask=" +
                                        std::to_string(skills.discovered));
        }
    }
}
