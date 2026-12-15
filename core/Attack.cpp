#include "Attack.h"
#include "GameConfig.h"
#include "Map.h"
#include "Rng.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace battle
{
double winProbability(double A, double D, double defMod)
{
    double defence = cfg::DEF_FACTOR * D * defMod;
    if (A <= 0) return 0.0;
    return A / (A + defence);
}

BattleResult resolve(Rng& rng, double A, double D, double defMod)
{
    BattleResult r;
    double Deff = D * defMod;
    r.taken = rng.chance(winProbability(A, D, defMod));
    if (r.taken)
        r.attackerLoss = rng.uniform(cfg::WIN_LOSS_MIN, cfg::WIN_LOSS_MAX) * Deff;
    else
    {
        r.attackerLoss = rng.uniform(cfg::FAIL_LOSS_MIN, cfg::FAIL_LOSS_MAX) * Deff;
        r.defenderLoss = rng.uniform(cfg::DEF_LOSS_MIN, cfg::DEF_LOSS_MAX) * A;
    }
    return r;
}

void frontier(const Map& map, int attacker, int target, std::vector<int>& out)
{
    out.clear();
    for (int i = 0; i < map.size(); ++i)
        if (map.isLand(i) && map.owner(i) == target && map.touchesOwner(i, attacker))
            out.push_back(i);
}

int tilesPerTick(int n, double mul)
{
    int k = (int)std::ceil(cfg::FRONT_ADVANCE_P * mul * n);
    return std::min(n, std::max(cfg::FRONT_MIN_TILES, k));
}
} // namespace battle
