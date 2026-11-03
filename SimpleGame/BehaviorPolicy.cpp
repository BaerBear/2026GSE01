#include "BehaviorPolicy.h"
#include <algorithm>

namespace prototype
{
    namespace
    {
        float Membership(float value, float low, float high)
        {
            const float t = (std::clamp)((value - low) / (high - low), 0.f, 1.f);
            return t * t * (3 - 2 * t);
        }
    }

    SurvivalDecision EvaluateSurvival(const SurvivalInput& input)
    {
        const float hp = (std::clamp)(input.health, 0.f, 1.f);
        const float injury = 1 - Membership(hp, .25f, .75f);
        const float hungry = Membership(input.hunger, .35f, .8f);
        const float strength = (std::clamp)(input.opponentStrength, 0.f, 2.f);
        const float crowd = (std::clamp)((input.nearbyThreats - 1) / 3.f, 0.f, 1.f);
        SurvivalDecision result;
        result.rest = (std::max)(injury, hungry * .9f);
        result.recover =
            input.recovering ? hp < .9f || input.hunger > .3f : hp <= .3f || result.rest > .58f;
        result.fight = (1 - injury) * .65f + input.combatSkill * .35f + input.aggression * .2f -
                       (strength - .5f) * .15f - crowd * .4f - (1 - input.combatSkill) * .45f;
        result.flee = injury * .9f + (1 - input.combatSkill) * .5f + strength * .15f + crowd * .4f;
        if (result.recover)
            result.flee += .5f;
        return result;
    }
}
