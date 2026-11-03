#pragma once

#include "Actor.h"

namespace prototype
{
    enum class EnemyBehavior
    {
        Patrol,
        Chase,
        Windup,
        Return
    };
    enum class EnemyTarget
    {
        None,
        Player,
        Citizen
    };

    class EnemyActor : public Actor
    {
    public:
        Position strike;
        bool boss = false;
        float health = 32;
        float maximumHealth = 32;
        float cooldown = 1;
        float warning = 0;
        float flash = 0;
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
        void ResetBrain(Position origin);
        bool Engaged() const;
        static const char* BehaviorName(EnemyBehavior behavior);

        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;
        void TakeDamage(PrototypeWorld& world, float amount);
        void TakeDamageFromNpc(PrototypeWorld& world, float amount, std::size_t citizen);

    private:
        void UpdateBrain(const ActorUpdateContext& context);
        bool TargetPosition(const PrototypeWorld& world, Position& position) const;
        void Perceive(PrototypeWorld& world);
        void SetBehavior(EnemyBehavior value);
        void Travel(PrototypeWorld& world, Position destination, float speed, float dt);
    };
}
