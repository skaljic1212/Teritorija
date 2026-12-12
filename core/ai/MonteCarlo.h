#pragma once
// Monte Carlo evaluation of an attack (spec 5.4) – the stochastic part of the AI.
// The bot cannot know how the dice will fall, so it plays the attack many times in a
// cheap model of the battle rules and measures how often it works and what it costs.
#include <vector>

class Rng;

namespace mc
{
// One tile the attack must take on its way, in route order.
// D < 0 means a neutral tile (fixed cost NEUTRAL_COST, no dice).
struct Step
{
    double D = -1;              // defender strength per tile at ARRIVAL time
    double defMod = 1.0;        // CITY_DEF_BONUS for city tiles
};

struct Result
{
    double pSuccess = 0;        // share of runs that took every step including the target
    double expectedLoss = 0;    // mean troops lost (committed - survivors)
    int runs = 0;
};

// Simulates `runs` attacks with `troops` committed, fighting through `steps` in order with the
// real battle formula (battle::resolve) and an own Rng (never the game's generator).
// Front model: A = surviving troops / frontWidth (the troops are spread over the whole shared
// border, as in the game), and a lost battle is retried until the tile falls or the troops are gone.
Result simulate(const std::vector<Step>& steps, double troops, int frontWidth, int runs, Rng& rng);
} // namespace mc
