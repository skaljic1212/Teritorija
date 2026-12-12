// Monte Carlo evaluation of an attack (see MonteCarlo.h)
#include "MonteCarlo.h"
#include "../Attack.h"
#include "../GameConfig.h"
#include "../Rng.h"

namespace mc
{
Result simulate(const std::vector<Step>& steps, double troops, int frontWidth, int runs, Rng& rng)
{
    Result res;
    res.runs = runs;
    if (runs <= 0 || troops <= 0) return res;
    int successes = 0;
    double lossSum = 0;
    for (int r = 0; r < runs; ++r)
    {
        double T = troops;
        bool ok = true;
        for (const Step& s : steps)
        {
            if (s.D < 0)                    // neutral: deterministic price
            {
                if (T < cfg::NEUTRAL_COST) { ok = false; break; }
                T -= cfg::NEUTRAL_COST;
                continue;
            }
            bool taken = false;
            while (!taken)                  // keep fighting for this tile
            {
                double A = T / std::max(1, frontWidth);
                if (T < 1.0) break;
                BattleResult b = battle::resolve(rng, A, s.D, s.defMod);
                T -= b.attackerLoss;
                taken = b.taken;
            }
            if (!taken || T <= 0) { ok = false; break; }
        }
        if (T < 0) T = 0;
        if (ok) ++successes;
        lossSum += troops - T;
    }
    res.pSuccess = double(successes) / runs;
    res.expectedLoss = lossSum / runs;
    return res;
}
} // namespace mc
