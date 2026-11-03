#pragma once

namespace prototype
{
    struct SurvivalInput
    {
        float health = 1, hunger = 0, aggression = 0, combatSkill = 0;
        float opponentStrength = 1;
        int nearbyThreats = 0;
        bool recovering = false;
    };

    struct SurvivalDecision
    {
        float rest = 0, fight = 0, flee = 0;
        bool recover = false;
    };

    // Smooth fuzzy memberships + utility arbitration. No world mutation or random decisions.
    SurvivalDecision EvaluateSurvival(const SurvivalInput& input);
}
