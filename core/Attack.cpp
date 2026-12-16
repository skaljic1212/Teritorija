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
    // only tiles next to the attacker's land can be on the front: scan its area (+1), in map order
    const Map::Box b = map.ownerBox(attacker);
    const int x0 = std::max(0, b.x0 - 1), x1 = std::min(map.width() - 1, b.x1 + 1);
    const int y0 = std::max(0, b.y0 - 1), y1 = std::min(map.height() - 1, b.y1 + 1);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
        {
            const int i = map.idx(x, y);
            if (map.owner(i) == target && map.isLand(i) && map.touchesOwner(i, attacker))
                out.push_back(i);
        }
}

int tilesPerTick(int n, double mul)
{
    int k = (int)std::ceil(cfg::FRONT_ADVANCE_P * mul * n);
    return std::min(n, std::max(cfg::FRONT_MIN_TILES, k));
}
} // namespace battle
