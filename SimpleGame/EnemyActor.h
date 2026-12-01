#pragma once

#include "Actor.h"
#include "AttackMotion.h"

namespace prototype
{
    enum class EnemyBehavior
    {
        Patrol,
        Chase,
        Windup,
        Return,
        Recover
    };
    enum class EnemyTarget
    {
        None,
        Player,
        Citizen
    };

    enum class EnemySpecies
    {
        Wolf,
        Boar,
        Bear,
        AshGoat,
        GraveHound,
        WildBoar,
        ForestBear,
        EmberStag,
        Count
    };

    enum class EnemyRank
    {
        Normal,
        Champion,
        Rare,
        Count
    };

    enum class EnemyAffix
    {
        None,
        Swift,
        Frenzied,
        Armored,
        Count
    };

    struct EnemyProfile
    {
        const wchar_t* name;
        int art;
        float maximumHealth, detection, speed, attackRange, windup, cooldown, damage, impactRadius;
        float projectileSpeed;
        float recovery, chargeSpeed;
        int soulReward, projectileCount;
        bool creature;
    };

    class EnemyActor : public Actor
    {
    public:
        Position strike;
        bool boss = false;
        EnemySpecies species = EnemySpecies::Wolf;
        EnemyRank rank = EnemyRank::Normal;
        EnemyAffix affix = EnemyAffix::None;
        float health = 32;
        float maximumHealth = 32;
        float cooldown = 1;
        float warning = 0;
        float recovery = 0;
        float flash = 0;
        float markTime = 0, markMultiplier = 1;
        AttackMotion attackMotion;
        EnemyBehavior behavior = EnemyBehavior::Patrol;
        EnemyTarget targetKind = EnemyTarget::None;
        int targetCitizen = -1;
        Position home, patrol, lastSeen;
        bool brainReady = false;
        float perception = 0, memory = 0, patrolWait = 0, repath = 0;
        std::uint64_t patrolSequence = 0;
        std::vector<Position> route;
        std::size_t waypoint = 0;

        float DetectionRange() const;
        const EnemyProfile& Profile() const;
        float DamageMultiplier() const;
        static const wchar_t* RankName(EnemyRank rank);
        static const wchar_t* AffixName(EnemyAffix affix);
        void ResetBrain(Position origin);
        static const char* BehaviorName(EnemyBehavior behavior);

        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;
        void TakeDamage(PrototypeWorld& world, float amount);
        void TakeDamageFromNpc(PrototypeWorld& world, float amount, std::size_t citizen);
        void Interrupt();

    private:
        void UpdateBrain(const ActorUpdateContext& context);
        void StartAttackMotion(double now);
        void Recover();
        bool Charge(PrototypeWorld& world, float seconds);
        bool TargetPosition(const PrototypeWorld& world, Position& position) const;
        void Perceive(PrototypeWorld& world);
        void SetBehavior(EnemyBehavior value);
        void Travel(PrototypeWorld& world, Position destination, float speed, float dt);
    };
}
