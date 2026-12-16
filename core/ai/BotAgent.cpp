// EN03 utility-based agent, EN04 goal tree, EN05 BFS, EN06 A*, Monte Carlo EU (see BotAgent.h)
#include "BotAgent.h"
#include "MonteCarlo.h"
#include "../Attack.h"
#include "../Game.h"
#include "../GameConfig.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>

const char* goalName(Goal g)
{
    switch (g)
    {
    case Goal::Defend: return "Defend";
    case Goal::Attack: return "Attack";
    case Goal::Expand: return "Expand";
    case Goal::Build:  return "Build";
    default:           return "Wait";
    }
}

static std::string fmt(const char* f, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

BotAgent::BotAgent(int id, const Personality& p)
: _id(id), _p(p), _mcRuns(cfg::MC_RUNS)
{
}

// ======================================================================== PERCEIVE (spec 5.1)
void MapScan::build(const Game& g)
{
    const Map& map = g.map();
    const RegionGraph& rg = g.regions();
    owners = (int)g.nations().size();
    count.assign((size_t)rg.count() * (owners + 1), 0);
    buildings.resize(rg.count());
    for (auto& b : buildings) b.clear();
    for (int i = 0; i < map.size(); ++i)
    {
        if (!map.isLand(i)) continue;
        const int r = rg.regionOf(i);
        count[(size_t)r * (owners + 1) + map.owner(i) + 1]++;
        if (map.tile(i).building != Building::None) buildings[r].push_back(i);
    }
}

void BotAgent::perceive(const Game& g, BotView& v) const
{
    const Map& map = g.map();
    const RegionGraph& rg = g.regions();
    const int nN = (int)g.nations().size();
    v.me = _id;
    const Nation& me = g.nation(_id);
    v.troops = me.troops;
    v.cap = g.troopCap(_id);
    v.gold = me.gold;
    v.myD = me.tiles ? me.troops / me.tiles : 0;

    v.nationD.assign(nN, 0);
    v.nationGrowth.assign(nN, 0);
    v.nationCapD.assign(nN, 0);
    for (const Nation& n : g.nations())
    {
        if (!n.alive || n.tiles == 0) continue;
        v.nationD[n.id] = n.troops / n.tiles;
        v.nationGrowth[n.id] = std::max(0.0, g.growthPerTick(n.id)) / n.tiles;
        v.nationCapD[n.id] = std::max(v.nationD[n.id], g.troopCap(n.id) / n.tiles);
    }

    const MapScan& scan = g.scan();
    v.regions.assign(rg.count(), BotView::RegionInfo());
    for (int r = 0; r < rg.count(); ++r)
    {
        const int* row = &scan.count[(size_t)r * (nN + 1)];
        v.regions[r].neutral = row[0];
        v.regions[r].tiles = row + 1;
        v.regions[r].buildings = &scan.buildings[r];
    }
    // my border and the land on the other side of it: only my own area (+1) has to be searched
    v.borderTiles.clear();
    v.frontTiles.clear();
    v.frontWith.assign(nN + 1, 0);
    const Map::Box b = map.ownerBox(_id);
    const int x0 = std::max(0, b.x0 - 1), x1 = std::min(map.width() - 1, b.x1 + 1);
    const int y0 = std::max(0, b.y0 - 1), y1 = std::min(map.height() - 1, b.y1 + 1);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
        {
            const int i = map.idx(x, y);
            if (!map.isLand(i)) continue;
            const int o = map.owner(i);
            if (o == _id)
            {
                if (!map.isBorder(i)) continue;
                v.borderTiles.push_back(i);
                v.regions[rg.regionOf(i)].startRegion = true;
            }
            else if (map.touchesOwner(i, _id))
            {
                v.frontTiles.push_back(i);
                v.frontWith[o + 1]++;
            }
        }

    // A* edge cost into a region: 1 + (strength of everything I would have to conquer) / COST_SCALE
    v.startRegions.clear();
    v.enterCost.assign(rg.count(), 1.0);
    for (int r = 0; r < rg.count(); ++r)
    {
        const auto& ri = v.regions[r];
        if (ri.startRegion) v.startRegions.push_back(r);
        double strength = ri.neutral * cfg::NEUTRAL_COST;
        for (int n = 0; n < nN; ++n)
            if (n != _id && ri.tiles[n]) strength += ri.tiles[n] * (g.allied(_id, n) ? 20 * cfg::COST_SCALE : v.nationD[n]);     // no way through an ally
        v.enterCost[r] = 1.0 + strength / cfg::COST_SCALE;
    }

    v.incoming.clear();
    v.outgoing.clear();
    for (const Attack& a : g.attacks())
    {
        if (!a.active) continue;
        if (a.target == _id) v.incoming.push_back(&a);
        if (a.attacker == _id) v.outgoing.push_back(&a);
    }
}

// ======================================================================== DECIDE: 1. Defend
// For each incoming attack, its front tiles are my tiles that may fall this tick.
// P(lose tile) uses the real battle formula with the attacker's local strength A.
// If a region's average P(lose) is above the personality's threshold, troops are pulled home:
// a multi-source BFS from the threatened tiles over my land finds the closest of my own attacks
// ("source with spare troops") and cancels it; its surviving troops return home at once and
// raise my per-tile defence D. Afterwards the bot stays careful for DEFENSIVE_TICKS
// (attack shares capped at DEFENSIVE_SHARE).
bool BotAgent::decideDefend(Game& g, const BotView& v)
{
    const Map& map = g.map();
    const RegionGraph& rg = g.regions();
    std::vector<double> pLose(map.size(), 0.0);
    std::vector<int> front;
    std::vector<int> threatened;
    for (const Attack* a : v.incoming)
    {
        battle::frontier(map, a->attacker, _id, front);
        if (front.empty()) continue;
        double A = a->troops / front.size();
        for (int t : front)
        {
            double mod = map.tile(t).building == Building::City ? cfg::CITY_DEF_BONUS : 1.0;
            double p = battle::winProbability(A, v.myD, mod);
            if (pLose[t] == 0) threatened.push_back(t);
            pLose[t] = std::max(pLose[t], p);
        }
    }
    _dbg.dangerTiles.clear();
    if (threatened.empty()) return false;

    // average P(lose) per region
    std::vector<double> sum(rg.count(), 0);
    std::vector<int> cnt(rg.count(), 0);
    for (int t : threatened)
    {
        sum[rg.regionOf(t)] += pLose[t];
        cnt[rg.regionOf(t)]++;
        if (pLose[t] > _p.defendThreshold) _dbg.dangerTiles.push_back(t);
    }
    int worst = -1;
    double worstP = 0;
    for (int r = 0; r < rg.count(); ++r)
        if (cnt[r] && sum[r] / cnt[r] > worstP)
        {
            worstP = sum[r] / cnt[r];
            worst = r;
        }
    if (worstP <= _p.defendThreshold) return false;

    _defensiveUntil = g.tickCount() + cfg::DEFENSIVE_TICKS;
    if (v.outgoing.empty()) return false;   // nothing to recall -> no action, fall through

    // BFS over my own land from the threatened tiles: distance to each of my attacks
    std::vector<int> sources;
    for (int t : threatened)
        if (rg.regionOf(t) == worst) sources.push_back(t);
    auto dist = search::bfsTiles(map, sources, [&](int t) { return map.owner(t) == _id; });
    const Attack* best = nullptr;
    int bestDist = 1 << 30;
    for (const Attack* a : v.outgoing)
    {
        if (a->troops < 5 * cfg::TROOP_UNIT) continue;        // not worth recalling
        // where the attack leaves my land: my tile closest to its focus
        int fx = map.xOf(a->focusTile), fy = map.yOf(a->focusTile);
        int srcTile = -1, bestD2 = 1 << 30;
        for (int t : v.borderTiles)
        {
            int dx = map.xOf(t) - fx, dy = map.yOf(t) - fy;
            if (dx * dx + dy * dy < bestD2) { bestD2 = dx * dx + dy * dy; srcTile = t; }
        }
        int d = (srcTile >= 0 && dist[srcTile] != search::UNREACHED) ? dist[srcTile] : 100000;
        if (d < bestDist) { bestDist = d; best = a; }
    }
    if (!best) return false;
    // Recall only if it really helps: the recalled troops must lower P(lose) noticeably.
    // Against an overwhelming attack, recalling is useless; attacking elsewhere is better.
    {
        double A = 0;
        for (const Attack* a : v.incoming) A = std::max(A, a->troops / std::max(1, a->lastFrontWidth));
        const Nation& me = g.nation(_id);
        double dNew = me.tiles ? (me.troops + best->troops) / me.tiles : 0;
        double gain = battle::winProbability(A, v.myD) - battle::winProbability(A, dNew);
        if (gain < cfg::DEFEND_MIN_GAIN) return false;
    }

    int attackId = best->id;
    double recalled = best->troops;
    g.cancelAttack(attackId);
    _dbg.goal = Goal::Defend;
    _dbg.goalPath = {"SURVIVE", fmt("hold R%d (avg P(lose)=%.2f)", worst, worstP),
                     fmt("recall attack #%d: %.0f troops (BFS dist %d)", attackId, recalled,
                         bestDist >= 100000 ? -1 : bestDist)};
    _dbg.targetRegion = worst;
    return true;
}

// ======================================================================== DECIDE: 2. Attack / Expand
// Which nation's land is the first leg toward focusTile? The owner of my closest frontier tile.
// How attractive a nation is as a target compared to others:
//  - the player is a target like any other,
//  - a nation already attacked by k other nations counts 1 / (1 + DOGPILE_K * k),
//    so the neighbours do not all jump on the same (weakest) nation at once.
double BotAgent::targetMul(const Game& g, int owner) const
{
    if (owner < 0) return 1.0;
    int others = 0;
    std::vector<bool> seen(g.nations().size(), false);
    for (const Attack& a : g.attacks())
        if (a.active && a.target == owner && a.attacker != _id && !seen[a.attacker] && !g.nation(a.attacker).isTribe)
        {
            seen[a.attacker] = true;
            ++others;
        }
    return 1.0 / (1.0 + cfg::DOGPILE_K * others);
}

int BotAgent::legTargetOwner(const Game& g, const BotView& v, int focusTile) const
{
    const Map& map = g.map();
    int fx = map.xOf(focusTile), fy = map.yOf(focusTile);
    int best = -2, bestD2 = 1 << 30;
    for (int i : v.frontTiles)
    {
        if (map.owner(i) >= 0 && g.allied(_id, map.owner(i))) continue;
        int dx = map.xOf(i) - fx, dy = map.yOf(i) - fy;
        if (dx * dx + dy * dy < bestD2) { bestD2 = dx * dx + dy * dy; best = map.owner(i); }
    }
    return best;
}

void BotAgent::collectCandidates(const Game& g, const BotView& v, std::vector<Candidate>& out) const
{
    const Map& map = g.map();
    const RegionGraph& rg = g.regions();
    out.clear();
    if (v.startRegions.empty()) return;

    auto blockDist = [&](int r)
    {
        int best = 1 << 30;
        for (int s : v.startRegions)
        {
            const Region& a = rg.region(s);
            const Region& b = rg.region(r);
            best = std::min(best, std::abs(a.rx - b.rx) + std::abs(a.ry - b.ry));
        }
        return best;
    };
    auto focusIn = [&](int r, int owner)  // tile of `owner` in r closest to the region centre
    {
        const Region& R = rg.region(r);
        int best = -1;
        double bestD = 1e18;
        for (int y = R.ry * cfg::REGION_SIZE; y < std::min(map.height(), (R.ry + 1) * cfg::REGION_SIZE); ++y)
            for (int x = R.rx * cfg::REGION_SIZE; x < std::min(map.width(), (R.rx + 1) * cfg::REGION_SIZE); ++x)
            {
                int i = map.idx(x, y);
                if (!map.isLand(i) || map.owner(i) != owner) continue;
                double d = (x - R.cx) * (x - R.cx) + (y - R.cy) * (y - R.cy);
                if (d < bestD) { bestD = d; best = i; }
            }
        return best;
    };

    bool peace = g.tickCount() < cfg::PEACE_TICKS;
    // (a) buildings: capital > city > factory, nearest first (max 4)
    struct B { double score; int tile; int region; double value; std::string label; bool enemy; };
    std::vector<B> bs;
    for (int r = 0; r < rg.count(); ++r)
        for (int t : *v.regions[r].buildings)
        {
            int o = map.owner(t);
            if (o == _id || (o >= 0 && g.allied(_id, o))) continue;
            if (peace && o >= 0) continue;
            double value;
            std::string label;
            bool isCapital = (o >= 0 && g.nation(o).capitalTile == t);
            if (isCapital) { value = cfg::V_CAPITAL * _p.cityValueMul; label = "capital of " + g.nation(o).name; }
            else if (map.tile(t).building == Building::City) { value = cfg::V_CITY * _p.cityValueMul; label = "city"; }
            else if (map.tile(t).building == Building::Factory) { value = cfg::V_FACTORY * _p.factoryValueMul; label = "factory"; }
            else { value = cfg::V_SHIELD; label = "shield"; }
            value *= std::max<int>(1, map.tile(t).level);      // a stack is captured as a whole
            if (o >= 0 && !isCapital) label += " of " + g.nation(o).name;
            if (o < 0) label = "neutral " + label;
            int d = blockDist(r);
            if (d > 5) continue;            // too far to plan for now
            bs.push_back({value / (1.0 + d), t, r, value, label, o >= 0});
        }
    std::sort(bs.begin(), bs.end(), [](const B& a, const B& b) { return a.score > b.score || (a.score == b.score && a.tile < b.tile); });
    for (size_t i = 0; i < bs.size() && out.size() < 4; ++i)
    {
        Candidate c;
        c.region = bs[i].region;
        c.tile = bs[i].tile;
        c.bonus = bs[i].value;
        c.label = "take " + bs[i].label + fmt(" (R%d)", bs[i].region);
        c.enemy = bs[i].enemy;
        out.push_back(c);
    }

    // (b) neutral land next to me: regions with the most neutral tiles (max 3)
    // (c) weak enemy land next to me: lowest defender strength (max 2)
    std::vector<std::pair<double, int>> neutralR, enemyR;
    std::vector<int> enemyOwner(rg.count(), -1);
    for (int r = 0; r < rg.count(); ++r)
    {
        if (!rg.region(r).isNode || blockDist(r) > 1) continue;
        const auto& ri = v.regions[r];
        if (ri.neutral >= 3) neutralR.push_back({-double(ri.neutral), r});
        int weakest = -1;
        for (int n = 0; n < (int)g.nations().size(); ++n)
        {
            if (n == _id || ri.tiles[n] < 3 || g.allied(_id, n)) continue;
            if (peace && !g.nation(n).isTribe) continue;     // in peace only tribes may be attacked
            // effective strength: weak AND not already fought by others
            if (weakest < 0 || v.nationD[n] / targetMul(g, n) < v.nationD[weakest] / targetMul(g, weakest)) weakest = n;
        }
        if (weakest >= 0)
        {
            enemyR.push_back({v.nationD[weakest], r});
            enemyOwner[r] = weakest;
        }
    }
    std::sort(neutralR.begin(), neutralR.end());
    std::sort(enemyR.begin(), enemyR.end());
    for (size_t i = 0; i < neutralR.size() && i < 3 && (int)out.size() < cfg::MAX_CANDIDATES; ++i)
    {
        Candidate c;
        c.region = neutralR[i].second;
        c.tile = focusIn(c.region, -1);
        c.label = fmt("expand into neutral R%d", c.region);
        c.expand = true;
        if (c.tile >= 0) out.push_back(c);
    }
    for (size_t i = 0; i < enemyR.size() && i < 2 && (int)out.size() < cfg::MAX_CANDIDATES; ++i)
    {
        Candidate c;
        c.region = enemyR[i].second;
        c.tile = focusIn(c.region, enemyOwner[c.region]);
        c.enemy = true;
        c.label = "break " + g.nation(enemyOwner[c.region]).name + fmt(" in R%d", c.region);
        if (c.tile >= 0) out.push_back(c);
    }
}

// Expected utility of one candidate (spec 5.4), best of the allowed troop shares.
void BotAgent::evaluate(const Game& g, const BotView& v, Candidate& c, Rng& mcRng)
{
    const Map& map = g.map();
    const RegionGraph& rg = g.regions();
    c.route = search::aStarRegions(rg, v.startRegions, c.region, v.enterCost);
    c.bfs = search::bfsRegions(rg, v.startRegions, c.region, v.enterCost);
    if (!c.route.found) return;

    // Build the list of tiles to take along the route (corridor abstraction, see MonteCarlo.h).
    // D is predicted at ARRIVAL: D_now + growth per tile * travel ticks (delayed effects).
    std::vector<mc::Step> steps;
    double value = 0;
    const auto& path = c.route.path;
    size_t first = path.size() > 1 ? 1 : 0;      // the start region is already at my border
    for (size_t k = first; k < path.size(); ++k)
    {
        int r = path[k];
        const auto& ri = v.regions[r];
        int nonOwn = ri.neutral;
        for (int n = 0; n < (int)g.nations().size(); ++n) if (n != _id) nonOwn += ri.tiles[n];
        if (nonOwn == 0) continue;
        double travelTicks = double(k * cfg::REGION_SIZE) / cfg::TROOP_SPEED;
        int take = std::min(nonOwn, cfg::MC_TILES_PER_REGION);
        int nNeutral = (int)std::lround(double(take) * ri.neutral / nonOwn);
        for (int i = 0; i < nNeutral; ++i)
        {
            steps.push_back(mc::Step{-1, 1});
            value += cfg::V_NEUTRAL_TILE * _p.neutralValueMul;
        }
        int rest = take - nNeutral;
        for (int n = 0; n < (int)g.nations().size() && rest > 0; ++n)
        {
            if (n == _id || ri.tiles[n] == 0) continue;
            int cntN = std::max(1, (int)std::lround(double(take) * ri.tiles[n] / nonOwn));
            cntN = std::min(cntN, rest);
            double D = std::min(v.nationCapD[n], v.nationD[n] + v.nationGrowth[n] * travelTicks);
            for (int i = 0; i < cntN; ++i)
            {
                steps.push_back(mc::Step{D, 1, g.nation(n).troops});
                value += cfg::V_ENEMY_TILE;
            }
            rest -= cntN;
        }
    }
    // the target tile itself (building tile defended with the city bonus)
    int to = map.owner(c.tile);
    if (to >= 0 && to != _id)
    {
        double travelTicks = double(path.size() * cfg::REGION_SIZE) / cfg::TROOP_SPEED;
        double D = std::min(v.nationCapD[to], v.nationD[to] + v.nationGrowth[to] * travelTicks);
        double mod = map.tile(c.tile).building == Building::City ? cfg::CITY_DEF_BONUS : 1.0;
        steps.push_back(mc::Step{D, mod, g.nation(to).troops});
    }
    // Delayed reward: a target several regions away pays off later and the world changes
    // on the way, so its value is discounted per region of travel.
    double discount = std::pow(cfg::TIME_DISCOUNT, double(path.size() - 1));

    // Neutral expansion: the front keeps taking neutral land as long as troops last, so the
    // gain depends on the share: tiles = min(neutral land around the target, troops / cost).
    int neutralAround = 0;
    if (c.expand)
    {
        neutralAround = v.regions[c.region].neutral;
        for (int nb : rg.region(c.region).neighbors) neutralAround += v.regions[nb].neutral;
    }

    // The attack is fought along the whole border with the first owner on the way,
    // so the troops are spread over that many tiles (A = troops / front length).
    int leg = legTargetOwner(g, v, c.tile);
    int frontWidth = (leg >= -1) ? std::max(1, v.frontWith[leg + 1]) : 1;

    // dogpiling: the reward from a nation's land and buildings is scaled
    double mul = 1.0;
    if (!c.expand)
    {
        int owner = leg >= 0 ? leg : to;
        mul = owner >= 0 && owner != _id ? targetMul(g, owner) : 1.0;
    }

    // value of one unit of troops for this bot now (armies grow from thousands to millions)
    const double unit = std::max(cfg::TROOP_UNIT, v.cap / std::max(1, g.nation(_id).tiles) / cfg::UNITS_PER_TILE);

    bool careful = g.tickCount() < _defensiveUntil;
    for (double share : cfg::SHARES)
    {
        if (careful && share > cfg::DEFENSIVE_SHARE + 1e-9) continue;
        double troops = v.troops * share;
        if (troops < 1) continue;
        if (c.expand)
        {
            int tiles = std::min(neutralAround, (int)(troops / cfg::NEUTRAL_COST));
            steps.assign(tiles, mc::Step{-1, 1});
            value = tiles * cfg::V_NEUTRAL_TILE * _p.neutralValueMul;
        }
        const int runs = std::max(10, (int)(_mcRuns * _p.mcRunsMul));
        mc::Result r = mc::simulate(steps, troops, c.expand ? 1 : frontWidth, runs, mcRng);
        _work += (long)runs * (long)steps.size();
        // land taken on the way counts (value = one lane, the front has frontWidth lanes); the building
        // only when the target is reached
        const double lanes = c.expand ? 1.0 : frontWidth;
        double eu = (r.progress * value * lanes + r.pSuccess * c.bonus * discount) * mul - _p.lossWeight * r.expectedLoss / unit
                  - _p.riskPenalty * (1.0 - r.pSuccess) * r.expectedLoss / unit;
        if (eu > c.eu)
        {
            c.eu = eu;
            c.p = r.pSuccess;
            c.loss = r.expectedLoss;
            c.share = share;
        }
    }
}

bool BotAgent::decideAttack(Game& g, const BotView& v)
{
    // gather troops first; neutral land has no defenders, so it is taken with a smaller army already
    const double reachable = std::min(v.cap, v.troops + std::max(0.0, g.growthPerTick(_id)) * cfg::READY_HORIZON);
    const bool ready = v.troops >= _p.attackReady * reachable;
    if (!ready && v.troops < cfg::EXPAND_READY * reachable) return false;

    std::vector<Candidate> cands;
    collectCandidates(g, v, cands);
    if (!ready) cands.erase(std::remove_if(cands.begin(), cands.end(), [](const Candidate& c) { return !c.expand; }), cands.end());
    _dbg.candidates = (int)cands.size();
    if (cands.empty()) return false;

    // Own generator for the simulations: seeded from (game seed, tick, bot) -> deterministic,
    // and the game's random sequence is not touched by the thousands of simulated battles.
    Rng mcRng(g.seed() * 2654435761u + (std::uint32_t)g.tickCount() * 40503u + (std::uint32_t)_id * 977u);
    for (Candidate& c : cands) evaluate(g, v, c, mcRng);

    // Softmax over actions with EU > 0 (spec 5.5): P(a) ~ exp(EU / T)
    std::vector<int> good;
    double maxEU = -1e300;
    for (int i = 0; i < (int)cands.size(); ++i)
        if (cands[i].route.found && cands[i].eu > 0)
        {
            good.push_back(i);
            maxEU = std::max(maxEU, cands[i].eu);
        }
    if (good.empty()) return false;
    std::vector<double> w;
    for (int i : good) w.push_back(std::exp((cands[i].eu - maxEU) / _p.temperature)); // shift for stability
    int pick = good[g.rng().pickWeighted(w)];
    Candidate& c = cands[pick];

    int legOwner = legTargetOwner(g, v, c.tile);
    if (legOwner == -2) return false;
    if (g.issueAttack(_id, c.tile, c.share, legOwner) < 0) return false;

    // ---- debug / goal tree: WIN -> target -> break regions along the route -> gather at border
    _dbg.goal = (c.enemy || c.bonus > 0) ? Goal::Attack : Goal::Expand;
    _dbg.route = c.route.path;
    _dbg.targetRegion = c.region;
    _dbg.targetTile = c.tile;
    _dbg.pSuccess = c.p;
    _dbg.eu = c.eu;
    _dbg.share = c.share;
    _dbg.aStar = c.route.stats;
    _dbg.bfs = c.bfs.stats;
    _dbg.aStarCost = c.route.cost;
    _dbg.bfsCost = c.bfs.cost;
    _dbg.aStarLen = (int)c.route.path.size();
    _dbg.bfsLen = (int)c.bfs.path.size();
    _dbg.goalPath = {"WIN", c.label};
    for (size_t k = c.route.path.size(); k-- > 1;)
        if (c.route.path[k] != c.region) _dbg.goalPath.push_back(fmt("break R%d", c.route.path[k]));
    _dbg.goalPath.push_back(fmt("gather troops at border R%d (%.0f%%)", c.route.path[0], c.share * 100));
    return true;
}

// ======================================================================== DECIDE: 3. Build
// Build where it is safest: the own tile farthest from any border (multi-source BFS from all
// border tiles, walking only over my land).
// Under attack: put a shield where the strongest enemy front pushes, unless that spot is
// already protected. Shields halve the enemy's capture speed there.
// Reaction time of a purchase: true while the bot is still "reaching for the button".
bool BotAgent::hesitate(Game& g, long& at, double mul) const
{
    const int d = (int)g.difficulty();
    if (at < 0) at = g.tickCount() + (long)(mul * g.rng().uniformInt(cfg::BOT_BUY_DELAY_MIN[d], cfg::BOT_BUY_DELAY_MAX[d]));
    return g.tickCount() < at;
}

bool BotAgent::decideShield(Game& g, const BotView& v)
{
    const Attack* threat = nullptr;
    for (const Attack* a : v.incoming)
        if (!threat || a->troops > threat->troops) threat = a;
    if (!threat || v.gold < g.buildCost(_id, Building::Shield)) { _shieldAt = -1; return false; }
    for (const Game::PendingView& p : g.pendingBuilds())        // one shield at a time
        if (p.nation == _id && p.b == Building::Shield) return false;
    if (hesitate(g, _shieldAt, 0.5)) return false;
    const Map& map = g.map();
    int fx = map.xOf(threat->focusTile), fy = map.yOf(threat->focusTile);
    int best = -1;
    double bestD = 1e18;
    for (int i = 0; i < map.size(); ++i)
    {
        if (map.owner(i) != _id || map.tile(i).building != Building::None || !map.touchesOwner(i, threat->attacker)) continue;
        double d = (map.xOf(i) - fx) * (map.xOf(i) - fx) + (map.yOf(i) - fy) * (map.yOf(i) - fy);
        if (d < bestD) { bestD = d; best = i; }
    }
    if (best < 0 || g.shieldFactor(best, _id) > 1.0 || !g.build(_id, best, Building::Shield)) return false;
    _shieldAt = -1;
    _dbg.goal = Goal::Build;
    _dbg.targetTile = best;
    _dbg.goalPath = {"SURVIVE", fmt("shield at (%d,%d) against %s", map.xOf(best), map.yOf(best), g.nation(threat->attacker).name.c_str())};
    return true;
}

bool BotAgent::decideBuild(Game& g, const BotView& v)
{
    if (!v.incoming.empty()) return decideShield(g, v);  // under threat: only shields
    int minCost = std::min(g.buildCost(_id, Building::City), g.buildCost(_id, Building::Factory));
    if (v.gold < minCost) { _buyAt = -1; return false; }
    if (hesitate(g, _buyAt, 1.0)) return false;

    Building b = g.rng().chance(_p.buildCityWeight) ? Building::City : Building::Factory;
    if (v.gold < g.buildCost(_id, b)) b = (b == Building::City) ? Building::Factory : Building::City;
    if (v.gold < g.buildCost(_id, b)) return false;

    const Map& map = g.map();
    auto dist = search::bfsTiles(map, v.borderTiles, [&](int t) { return map.owner(t) == _id; });
    int best = -1, bestD = 0;
    for (int i = 0; i < map.size(); ++i)
        if (map.owner(i) == _id && dist[i] > bestD && map.tile(i).building == Building::None)
        {
            bestD = dist[i];
            best = i;
        }
    // enough sites of this type: stack on a safe one (at least half as deep as the best empty tile),
    // the lowest stack first, so that one lost tile does not cost everything
    int sites = 0, stackTile = -1;
    for (int i = 0; i < map.size(); ++i)
        if (map.owner(i) == _id && map.tile(i).building == b)
        {
            ++sites;
            if (map.tile(i).level < cfg::MAX_STACK && dist[i] * 2 >= bestD && dist[i] > 0 && !g.underConstruction(i) &&
                (stackTile < 0 || map.tile(i).level < map.tile(stackTile).level)) stackTile = i;
        }
    if (stackTile >= 0 && (sites >= cfg::BOT_SITES || best < 0)) { best = stackTile; bestD = dist[stackTile]; }
    if (best < 0 || !g.build(_id, best, b)) return false;
    _buyAt = -1;
    _dbg.goal = Goal::Build;
    _dbg.targetTile = best;
    _dbg.goalPath = {"GROW", fmt("build %s at (%d,%d), %d tiles from border", b == Building::City ? "City" : "Factory",
                                 map.xOf(best), map.yOf(best), bestD)};
    return true;
}

// ======================================================================== ALLIANCES
double BotAgent::allianceScore(const Game& g, int other) const
{
    const Nation& me = g.nation(_id);
    const Nation& he = g.nation(other);
    const double mine = me.troops + g.troopsInAttacks(_id), his = he.troops + g.troopsInAttacks(other);
    double threat = 0;
    bool atWar = false;
    for (const Attack& a : g.attacks())
    {
        if (!a.active) continue;
        if (a.target == _id && a.attacker != other) threat += a.troops;
        if (a.target == other && a.attacker == _id) atWar = true;
    }
    double s = cfg::ALLY_BASE + cfg::ALLY_STRENGTH * his / std::max(1.0, mine + his);
    s += cfg::ALLY_THREAT * std::min(1.0, threat / std::max(1.0, me.troops));
    s -= cfg::ALLY_LEADER * std::max(0.0, g.landShare(other) - cfg::ALLY_LEADER_FROM);
    s -= cfg::ALLY_PER_ALLY * g.allies(other) + cfg::ALLY_PER_BETRAYAL * he.betrayals;
    if (atWar) s -= cfg::ALLY_AT_WAR;
    if (_p.type == PersonalityType::Cautious) s += cfg::ALLY_PERSONALITY;
    if (_p.type == PersonalityType::Aggressive) s -= cfg::ALLY_PERSONALITY;
    return s;
}

// ======================================================================== THINK
void BotAgent::think(Game& g)
{
    auto t0 = std::chrono::steady_clock::now();
    _work = 0;
    BotView v;
    perceive(g, v);

    // keep the danger tiles of this decision; reset the rest of the debug record
    _dbg.tick = g.tickCount();
    _dbg.goal = Goal::Wait;
    _dbg.goalPath.clear();
    _dbg.route.clear();
    _dbg.targetRegion = _dbg.targetTile = -1;
    _dbg.pSuccess = _dbg.eu = _dbg.share = 0;
    _dbg.candidates = 0;
    _dbg.regionCost = v.enterCost;

    bool acted = decideDefend(g, v)     // 1. Defend
              || decideAttack(g, v)     // 2. Attack / Expand
              || decideBuild(g, v);     // 3. Build
    if (!acted)                         // 4. Wait
        _dbg.goalPath = {"GROW", v.troops < _p.attackReady * v.cap ? "wait: gather troops" : "wait: no good target"};

    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    _dbg.decisionMs = ms;
    _dbg.mcRuns = _mcRuns;
    _dbg.mcWork = _work;
    // Keep decisions inside the ~5 ms budget with fewer Monte Carlo runs when needed.
    // The budget is measured in simulated tile-steps (MC_WORK_BUDGET, calibrated so that it
    // takes about DECISION_BUDGET_MS) instead of wall time: wall time differs between machines
    // and runs, which would make the same seed play differently and break replays.
    if (_work > cfg::MC_WORK_BUDGET)
        _mcRuns = std::max(cfg::MC_RUNS_MIN, (int)(_mcRuns * 0.75));
    else if (_work < cfg::MC_WORK_BUDGET * 0.4 && _mcRuns < cfg::MC_RUNS)
        _mcRuns = std::min(cfg::MC_RUNS, _mcRuns + 10);
}
