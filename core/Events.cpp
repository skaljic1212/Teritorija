#include "Events.h"
#include "Game.h"
#include "GameConfig.h"
#include <set>
#include <vector>

namespace events
{
static int randomAliveNation(Game& g, const std::vector<int>& eligible)
{
    if (eligible.empty()) return -1;
    return eligible[g.rng().uniformInt(0, (int)eligible.size() - 1)];
}

GameEvent maybeTrigger(Game& g)
{
    GameEvent ev;
    if (g.tickCount() == 0 || g.tickCount() % cfg::EVENT_INTERVAL != 0) return ev;
    if (!g.rng().chance(cfg::EVENT_CHANCE)) return ev;

    int kind = g.rng().pickWeighted({cfg::W_REVOLT, cfg::W_PLAGUE, cfg::W_HARVEST});
    std::vector<int> alive;
    for (const Nation& n : g.nations())
        if (n.alive && !n.isTribe) alive.push_back(n.id);   // events hit real nations only

    ev.tick = g.tickCount();
    if (kind == 0)
    {
        // Revolt: nations that own land in >= REVOLT_MIN_REGIONS regions are eligible
        const Map& map = g.map();
        const RegionGraph& rg = g.regions();
        std::vector<std::set<int>> regionsOf(g.nations().size());
        for (int i = 0; i < map.size(); ++i)
            if (map.isLand(i) && map.owner(i) >= 0)
                regionsOf[map.owner(i)].insert(rg.regionOf(i));
        std::vector<int> eligible;
        for (int n : alive)
            if ((int)regionsOf[n].size() >= cfg::REVOLT_MIN_REGIONS) eligible.push_back(n);
        int victim = randomAliveNation(g, eligible);
        if (victim < 0) return GameEvent();          // nobody big enough -> no event
        std::vector<int> regs(regionsOf[victim].begin(), regionsOf[victim].end());
        int region = regs[g.rng().uniformInt(0, (int)regs.size() - 1)];
        int lost = 0;
        for (int i = 0; i < map.size(); ++i)
            if (map.isLand(i) && map.owner(i) == victim && rg.regionOf(i) == region)
            {
                g.setOwner(i, -1);
                ++lost;
            }
        ev.type = EventType::Revolt;
        ev.nation = victim;
        ev.region = region;
        ev.amount = lost;
    }
    else if (kind == 1)
    {
        int victim = randomAliveNation(g, alive);
        if (victim < 0) return GameEvent();
        Nation& n = g.nationMut(victim);
        double loss = n.troops * cfg::PLAGUE_LOSS;
        n.troops -= loss;
        ev.type = EventType::Plague;
        ev.nation = victim;
        ev.amount = (int)loss;
    }
    else
    {
        int lucky = randomAliveNation(g, alive);
        if (lucky < 0) return GameEvent();
        g.nationMut(lucky).gold += cfg::HARVEST_GOLD;
        ev.type = EventType::Harvest;
        ev.nation = lucky;
        ev.amount = cfg::HARVEST_GOLD;
    }
    return ev;
}
} // namespace events
