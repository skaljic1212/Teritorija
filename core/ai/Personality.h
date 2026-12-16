#pragma once
// Bot personalities (spec 5.6): same agent code, different numbers.
// Utility-based agent (EN03): these weights shape the utility function and the softmax.

enum class PersonalityType { Aggressive = 0, Economic = 1, Cautious = 2 };

struct Personality
{
    PersonalityType type = PersonalityType::Aggressive;
    const char* name = "aggressive";
    double riskPenalty = 0.1;       // RISK_PENALTY in EU: punishes (1-P) * committed troops
    double lossWeight = 0.25;       // LOSS_WEIGHT in EU: price of one lost troop in "value" units
    double temperature = 1.0;       // softmax temperature: low = greedy, high = more random
    double defendThreshold = 0.30;  // region avg P(lose) that triggers Defend
    double attackReady = 0.45;      // attack only when home troops >= this * troop cap
    double cityValueMul = 1.0;      // multiplies V_CITY / V_CAPITAL
    double neutralValueMul = 1.0;   // multiplies V_NEUTRAL_TILE
    double factoryValueMul = 1.0;   // multiplies V_FACTORY
    double buildCityWeight = 0.5;   // P(build City) vs Factory when building
    double mcRunsMul = 1.0;         // multiplier of cfg::MC_RUNS

    static Personality make(PersonalityType t)
    {
        Personality p;
        p.type = t;
        switch (t)
        {
        case PersonalityType::Aggressive:
            p.name = "aggressive";
            p.riskPenalty = 0.05; p.lossWeight = 0.28; p.temperature = 0.6;
            p.defendThreshold = 0.22; p.attackReady = 0.50;
            p.cityValueMul = 1.5; p.buildCityWeight = 0.8;
            break;
        case PersonalityType::Economic:
            p.name = "economic";
            p.riskPenalty = 0.10; p.lossWeight = 0.29; p.temperature = 0.5;
            p.defendThreshold = 0.22; p.attackReady = 0.50;
            p.neutralValueMul = 1.6; p.factoryValueMul = 1.5; p.buildCityWeight = 0.5;
            break;
        case PersonalityType::Cautious:
            p.name = "cautious";
            p.riskPenalty = 0.35; p.lossWeight = 0.30; p.temperature = 0.3;
            p.defendThreshold = 0.20; p.attackReady = 0.50;
            p.buildCityWeight = 0.6;
            break;
        }
        // every bot plays with the sharp settings that used to be "Hard": little randomness in the
        // softmax, less fear of risk, more simulations (attackReady: growth is best near 42 % of the cap)
        p.temperature *= 0.4;
        p.riskPenalty *= 0.5;
        p.mcRunsMul = 1.5;
        return p;
    }
};
