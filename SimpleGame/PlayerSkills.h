#pragma once

#include <array>
#include <cstdint>
#include <iosfwd>

namespace prototype
{
    class PrototypeWorld;

    enum class SkillId
    {
        DashShot,
        HunterMark,
        SoulWave,
        Count
    };

    struct SkillProgress
    {
        int rank = 0;
        int branch = 0;
    };

    class PlayerSkills
    {
    public:
        static constexpr int Count = int(SkillId::Count);
        static constexpr int MaxRank = 10;
        std::uint32_t discovered = 0;
        int points = 0;
        std::array<SkillProgress, Count> learned{};
        std::array<float, Count> cooldowns{};
        float dashShotTime = 0;

        static const wchar_t* Name(SkillId skill);
        static const wchar_t* Description(SkillId skill);
        static const wchar_t* DiscoveryHint(SkillId skill);
        static const wchar_t* BranchName(SkillId skill, int branch);
        static const wchar_t* BranchDescription(SkillId skill, int branch);
        bool Known(SkillId skill) const;
        void Tick(float dt);
        void ResetLife();
        bool Train(PrototypeWorld& world, SkillId skill, int branch);
        bool Use(PrototypeWorld& world, SkillId skill);
        void OnDash(PrototypeWorld& world);
        float ShotMultiplier() const;
        void Write(std::ostream& out) const;
        bool Read(std::istream& in, int level);
    };
}
