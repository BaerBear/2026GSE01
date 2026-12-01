#include "EnemyActor.h"
#include "PrototypeWorld.h"
#include <array>
#include <cmath>

namespace prototype
{
    const EnemyProfile& EnemyActor::Profile() const
    {
        static constexpr EnemyProfile base[] = {
            {L"잿빛 신도", 1, 32, 8, 2.45f, 1.25f, .32f, .95f, 9, 1, 0, .65f, 0, 8, 1, false},
            {L"돌격 신도", 2, 46, 7, 2.7f, 4.2f, .8f, 1.1f, 12, .85f, 0, .95f, 10.5f, 12, 1, false},
            {L"중갑 신도", 3, 72, 7, 1.8f, 1.65f, .72f, 1.45f, 17, 1.8f, 0, 1.1f, 0, 20, 1, false},
            {L"잔불 술사", 5, 36, 10, 1.95f, 6.5f, .6f, 1.1f, 8, .48f, 8.5f, .8f, 0, 14, 1, false},
            {L"묘지 사냥개", 0, 24, 9, 3.1f, 1.1f, .24f, .8f, 6, .7f, 0, .5f, 0, 7, 1, true},
            {L"황야 멧돼지", 2, 52, 8, 2.5f, 3.6f, .7f, 1.2f, 13, .9f, 0, .95f, 10.5f, 14, 1, true},
            {L"썩은 숲 곰", 3, 90, 8, 1.55f, 1.8f, .8f, 1.6f, 20, 1.9f, 0, 1.15f, 0, 24, 1, true},
            {L"잿불 사슴", 4, 40, 10, 2.2f, 6, .7f, 1.2f, 7, .48f, 7.5f, .85f, 0, 16, 3, true},
        };
        static constexpr EnemyProfile bossProfile{L"재 먹는 사냥개 그라브",
                                                  0,
                                                  620,
                                                  10,
                                                  1.55f,
                                                  4.8f,
                                                  .9f,
                                                  2.f,
                                                  28,
                                                  2.2f,
                                                  0,
                                                  .9f,
                                                  0,
                                                  100,
                                                  1,
                                                  true};
        static_assert(sizeof(base) / sizeof(base[0]) == int(EnemySpecies::Count));
        // All rank/affix variants share an immutable table, including after save reload.
        static const auto variants = []
        {
            std::array<std::array<std::array<EnemyProfile, int(EnemySpecies::Count)>,
                                  int(EnemyAffix::Count)>,
                       int(EnemyRank::Count)>
                result{};
            constexpr float health[] = {1, 1.8f, 2.8f};
            constexpr float damage[] = {1, 1.15f, 1.35f};
            constexpr int reward[] = {1, 3, 6};
            for (int rank = 0; rank < int(EnemyRank::Count); ++rank)
                for (int affix = 0; affix < int(EnemyAffix::Count); ++affix)
                    for (int species = 0; species < int(EnemySpecies::Count); ++species)
                    {
                        auto stats = base[species];
                        stats.maximumHealth = std::round(stats.maximumHealth * health[rank]);
                        stats.damage *= damage[rank];
                        stats.soulReward *= reward[rank];
                        if (affix == int(EnemyAffix::Swift))
                            stats.speed *= 1.3f;
                        if (affix == int(EnemyAffix::Frenzied))
                        {
                            stats.cooldown *= .8f;
                            stats.recovery *= .8f;
                        }
                        if (rank == int(EnemyRank::Rare) && stats.projectileSpeed > 0)
                            stats.projectileCount = 3;
                        result[rank][affix][species] = stats;
                    }
            return result;
        }();
        return boss ? bossProfile : variants[int(rank)][int(affix)][int(species)];
    }

    const wchar_t* EnemyActor::RankName(EnemyRank rank)
    {
        const wchar_t* names[] = {L"일반", L"정예", L"희귀 정예"};
        return names[int(rank)];
    }

    const wchar_t* EnemyActor::AffixName(EnemyAffix affix)
    {
        const wchar_t* names[] = {L"", L"질주", L"광폭", L"철갑"};
        return names[int(affix)];
    }

    float EnemyActor::DamageMultiplier() const
    {
        if (recovery > 0)
            return 1.5f;
        return affix == EnemyAffix::Armored ? .65f : 1.f;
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
        health -= amount * DamageMultiplier() * (markTime > 0 ? markMultiplier : 1.f);
        flash = .15f;
        if (health <= 0)
        {
            world.combat.Defeat(world, *this);
            world.Scene().Destroy(Id());
        }
    }

}
