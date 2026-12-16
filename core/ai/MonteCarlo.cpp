// Monte Carlo evaluation of an attack (see MonteCarlo.h)
#include "MonteCarlo.h"
#include "../Attack.h"
#include "../GameConfig.h"
#include "../Rng.h"
#include <algorithm>

namespace mc
{
Result simulate(const std::vector<Step>& steps, double troops, int frontWidth, int runs, Rng& rng)
{
    Result res;
    res.runs = runs;
    if (runs <= 0 || troops <= 0) return res;
    // only neutral land: no dice, every run would give the same result, so one is enough
    if (std::all_of(steps.begin(), steps.end(), [](const Step& s) { return s.D < 0; })) runs = 1;
    int successes = 0;
    double lossSum = 0;
    long layers = 0;
    const double lanes = std::max(1, frontWidth);
    for (int r = 0; r < runs; ++r)
    {
        double T = troops;
        bool ok = true;
        for (const Step& s : steps)
        {
            if (s.D < 0)                    // neutral: deterministic price
            {
                if (T < cfg::NEUTRAL_COST * lanes) { ok = false; break; }
                T -= cfg::NEUTRAL_COST * lanes;
                ++layers;
                continue;
            }
            bool taken = false;
            while (!taken)                  // keep fighting for this tile
            {
                double A = T / std::max(1, frontWidth);
                if (T < 1.0) break;
                BattleResult b = battle::resolve(rng, A, s.D, s.defMod);
                T -= b.attackerLoss * lanes;
                if (s.defTroops > 0)
                {
                    const double speed = std::clamp(T / s.defTroops / cfg::RATIO_FULL_SPEED, cfg::SPEED_MIN, 1.0);
                    T -= cfg::ATTACK_ATTRITION * troops / (cfg::FRONT_ADVANCE_P * cfg::ENEMY_ADVANCE_MUL * speed);
                }
                taken = b.taken;
            }
            if (!taken || T <= 0) { ok = false; break; }
            ++layers;
        }
        if (T < 0) T = 0;
        if (ok) ++successes;
        lossSum += troops - T;
    }
    res.pSuccess = double(successes) / runs;
    res.expectedLoss = lossSum / runs;
    res.progress = steps.empty() ? 1.0 : double(layers) / (double(runs) * steps.size());
    return res;
}
} // namespace mc
