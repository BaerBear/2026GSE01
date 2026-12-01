#pragma once

#include "Actor.h"
#include "AttackMotion.h"

namespace prototype
{
    class PlayerActor : public Actor
    {
    public:
        PlayerActor();
        float health = 100;
        AttackMotion attackMotion;
        static constexpr float DashDistance = 3.f;
        static constexpr float DashDuration = .18f;
        static constexpr float DashInterval = 1.f;
        bool Dash(const PrototypeWorld& world, float screenX, float screenY);
        void CancelDash();
        void ResetMovement();
        bool IsDashing() const;
        float DashCooldown() const;

        float FacingX() const
        {
            return facingX;
        }

        float FacingY() const
        {
            return facingY;
        }

        UpdatePhase Phase() const override;
        void Update(const ActorUpdateContext& context) override;

    private:
        float facingX = .70710678f, facingY = .70710678f;
        float dashX = 0, dashY = 0, dashRemaining = 0, dashCooldown = 0;
        bool dashSkillTriggered = false;
        void AutoAttack(PrototypeWorld& world, float dt);
    };
}
