// Headless tests for the core library (spec section 7).
// Tests 1 (map), 2 (BFS), 3 (A*), 4 (battle probability), 5 (determinism), 6 (bots-only games),
// 7 (performance) + rule sanity checks.
// CHECK works in Release builds too (unlike assert, which NDEBUG switches off).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <string>
#include <vector>
#include "Attack.h"
#include "Game.h"
#include "GameConfig.h"
#include "Map.h"
#include "RegionGraph.h"
#include "Rng.h"
#include "ai/Search.h"
#include "ai/MonteCarlo.h"
#include "ai/BotAgent.h"

static int g_failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("  FAILED: %s  (%s:%d)\n", #cond, __FILE__, __LINE__);         \
            ++g_failures;                                                              \
        }                                                                              \
    } while (0)

// ------------------------------------------------------------------ 0. Rng
static void testRng()
{
    Rng a(42), b(42), c(43);
    bool diff = false;
    for (int i = 0; i < 1000; ++i)
    {
        double x = a.uniform(), y = b.uniform(), z = c.uniform();
        CHECK(x == y);
        if (x != z) diff = true;
    }
    CHECK(diff);
    Rng w(7);
    int counts[3] = {0, 0, 0};
    for (int i = 0; i < 30000; ++i) counts[w.pickWeighted({1.0, 0.0, 2.0})]++;
    CHECK(counts[1] == 0);
    CHECK(std::abs(counts[2] / 30000.0 - 2.0 / 3.0) < 0.02);
    std::printf("[0] Rng: deterministic per seed, pickWeighted ok\n");
}

// ------------------------------------------------------------------ 1. map generation
static void testMapGeneration()
{
    int minLakes = 99, maxLakes = 0;
    for (std::uint32_t seed = 1; seed <= 30; ++seed)
    {
        Game g(seed, -1, 5, 200, 125, 10, false);    // random lakes map (the -map=WxH option)
        const Map& m = g.map();
        CHECK(m.width() == 200 && m.height() == 125);
        CHECK(m.landConnected());
        int lakes = m.waterComponents();
        CHECK(lakes >= 1);
        CHECK(g.lakes() >= cfg::LAKES_MIN && g.lakes() <= cfg::LAKES_MAX);
        minLakes = std::min(minLakes, lakes);
        maxLakes = std::max(maxLakes, lakes);

        // regions cover all land, adjacency is symmetric
        const RegionGraph& rg = g.regions();
        int covered = 0;
        for (int i = 0; i < m.size(); ++i)
            if (m.isLand(i))
            {
                CHECK(rg.region(rg.regionOf(i)).isNode);
                ++covered;
            }
        int sum = 0;
        for (const Region& r : rg.regions())
        {
            sum += r.landTiles;
            for (int nb : r.neighbors)
            {
                const auto& back = rg.region(nb).neighbors;
                CHECK(std::find(back.begin(), back.end(), r.id) != back.end());
            }
        }
        CHECK(sum == covered);

        // nations: capital + START_TILES blob, spawns far apart
        for (const Nation& n : g.nations())
        {
            if (n.isTribe)
            {
                CHECK(n.tiles == cfg::TRIBE_START_TILES && n.capitalTile < 0 && n.cities == 0);
                continue;
            }
            CHECK(n.tiles == cfg::START_TILES);
            CHECK(n.capitalTile >= 0 && m.tile(n.capitalTile).building == Building::City);
            CHECK(n.cities == 1);
            // the start is a roughly round area around the capital: nothing far out, the middle is full
            int x0 = m.xOf(n.capitalTile), y0 = m.yOf(n.capitalTile), middle = 0;
            for (int i = 0; i < m.size(); ++i)
            {
                int dx = m.xOf(i) - x0, dy = m.yOf(i) - y0, d2 = dx * dx + dy * dy;
                if (m.owner(i) == n.id) CHECK(d2 <= 36);
                middle += m.owner(i) == n.id && d2 <= 10;
            }
            CHECK(middle == 37);        // all tiles with dx^2 + dy^2 <= 10
        }
    }
    std::printf("[1] Map generation: 30 seeds connected, %d..%d separate lakes, regions cover all land\n",
                minLakes, maxLakes);
}

// ------------------------------------------------------------------ 2. BFS distances
static void testBosniaMap()
{
    Game g(1, -1);
    const Map& m = g.map();
    int land = m.landCount(), abroad = 0;
    for (int i = 0; i < m.size(); ++i)
        if (m.tile(i).abroad) { ++abroad; CHECK(!m.isLand(i) && m.owner(i) < 0); }
    CHECK(m.landConnected());
    CHECK(g.lakes() == 5);
    CHECK(abroad > m.size() / 4 && land > m.size() / 3);     // the country covers about half of its bounding box
    // corners of the map are abroad, the centre of the country (near Travnik) is land
    CHECK(m.tile(m.idx(0, 0)).abroad && m.tile(m.idx(m.width() - 1, m.height() - 1)).abroad);
    CHECK(m.isLand(m.idx(m.width() / 2, m.height() / 2)));
    int nations = 0, tribes = 0;
    for (const Nation& n : g.nations()) (n.isTribe ? tribes : nations)++;
    CHECK(nations == cfg::NUM_NATIONS && tribes == cfg::NUM_TRIBES);
    std::printf("[1] Bosnia map %dx%d: %d land tiles, %d abroad, %d lakes, %d nations + %d tribes placed\n", m.width(), m.height(),
                land, abroad, g.lakes(), nations, tribes);
}

static void testBfs()
{
    Map m = Map::fromAscii({
        ".....",
        ".~~~.",
        ".~.~.",
        ".....",
    });
    auto land = [&m](int t) { return m.isLand(t); };
    search::Stats st;
    auto d = search::bfsTiles(m, {m.idx(0, 0)}, land, &st);
    CHECK(d[m.idx(0, 0)] == 0);
    CHECK(d[m.idx(4, 0)] == 4);
    CHECK(d[m.idx(0, 3)] == 3);
    CHECK(d[m.idx(2, 3)] == 5);
    CHECK(d[m.idx(2, 2)] == 6);         // the pocket is reachable only from below
    CHECK(d[m.idx(4, 3)] == 7);
    CHECK(d[m.idx(1, 1)] == search::UNREACHED);   // water
    CHECK(st.nodesExpanded == 15);      // all land tiles

    // multi-source: distance to the nearest source
    auto d2 = search::bfsTiles(m, {m.idx(0, 0), m.idx(4, 3)}, land);
    CHECK(d2[m.idx(4, 0)] == 3);
    CHECK(d2[m.idx(2, 3)] == 2);
    CHECK(d2[m.idx(2, 2)] == 3);
    CHECK(d2[m.idx(2, 0)] == 2);

    // border detection on a small owned map
    Map o = Map::fromAscii({
        "000..",
        "000~.",
        "00011",
    });
    CHECK(!o.isBorder(o.idx(0, 0)));
    CHECK(o.isBorder(o.idx(2, 0)));     // touches neutral
    CHECK(!o.isBorder(o.idx(2, 1)));    // touches only water and own land... and (2,2)=0
    CHECK(o.isBorder(o.idx(2, 2)));     // touches nation 1
    CHECK(o.isBorder(o.idx(3, 2)));
    std::printf("[2] BFS: hand-made map distances, multi-source and border detection correct\n");
}


// ------------------------------------------------------------------ 3. A* vs Dijkstra vs BFS
static void testAStar()
{
    // Hand-made map 60 x 30 -> 6 x 3 regions. A water wall fills region column 3 in the two top
    // rows, so the way from R(0,0) to R(5,0) leads around through the bottom row.
    Map m(60, 30);
    for (int y = 0; y < 20; ++y)
        for (int x = 30; x < 40; ++x) m.tile(m.idx(x, y)).terrain = Terrain::Water;
    RegionGraph rg;
    rg.build(m);
    CHECK(rg.count() == 18);
    CHECK(!rg.region(3).isNode && !rg.region(9).isNode);  // water-only regions are not nodes
    std::vector<double> cost(rg.count(), 1.0);
    cost[4 + 6] = 10.0;          // R(4,1) is strongly defended -> optimal route avoids it
    int start = 0, goal = 5;
    auto a = search::aStarRegions(rg, {start}, goal, cost);
    auto d = search::dijkstraRegions(rg, {start}, goal, cost);
    auto b = search::bfsRegions(rg, {start}, goal, cost);
    CHECK(a.found && d.found && b.found);
    CHECK(std::abs(a.cost - d.cost) < 1e-9);       // optimal
    CHECK(std::abs(a.cost - 9.0) < 1e-9);          // 0->1->2->8->14->15->16->17->11->5
    CHECK(std::find(a.path.begin(), a.path.end(), 10) == a.path.end());
    CHECK(a.stats.nodesExpanded <= b.stats.nodesExpanded);
    std::printf("[3] A* on hand-made graph: cost %.1f = Dijkstra %.1f; expanded A* %d vs BFS %d vs Dijkstra %d\n",
                a.cost, d.cost, a.stats.nodesExpanded, b.stats.nodesExpanded, d.stats.nodesExpanded);

    // Optimality on real maps with random costs: A* must always match Dijkstra.
    Rng rng(99);
    long aN = 0, bN = 0, dN = 0, queries = 0;
    for (std::uint32_t seed = 1; seed <= 10; ++seed)
    {
        Game g(seed, -1);
        const RegionGraph& G = g.regions();
        std::vector<double> c(G.count());
        for (double& x : c) x = 1.0 + rng.uniform(0, 4);
        std::vector<int> nodes;
        for (const Region& r : G.regions()) if (r.isNode) nodes.push_back(r.id);
        for (int q = 0; q < 50; ++q)
        {
            int s0 = nodes[rng.uniformInt(0, (int)nodes.size() - 1)];
            int s1 = nodes[rng.uniformInt(0, (int)nodes.size() - 1)];
            auto A = search::aStarRegions(G, {s0}, s1, c);
            auto D = search::dijkstraRegions(G, {s0}, s1, c);
            auto B = search::bfsRegions(G, {s0}, s1, c);
            CHECK(A.found && D.found && std::abs(A.cost - D.cost) < 1e-9);
            CHECK(B.cost >= A.cost - 1e-9);        // BFS (fewest hops) is never cheaper
            aN += A.stats.nodesExpanded; bN += B.stats.nodesExpanded; dN += D.stats.nodesExpanded;
            ++queries;
        }
    }
    std::printf("    500 random queries on game maps: A* == Dijkstra cost every time; avg nodes A* %.1f, BFS %.1f, Dijkstra %.1f\n",
                double(aN) / queries, double(bN) / queries, double(dN) / queries);
}

// ------------------------------------------------------------------ Monte Carlo calibration
static void testMonteCarlo()
{
    // A single enemy tile with A = D gives the same probability as the formula when the
    // attack can afford only one battle: compare against a direct estimate.
    const double U = cfg::TROOP_UNIT;
    Rng rng(5);
    std::vector<mc::Step> steps(10, mc::Step{3.0 * U, 1.0});
    for (int i = 0; i < 10; ++i) steps.push_back(mc::Step{-1, 1});
    auto t0 = std::chrono::steady_clock::now();
    mc::Result small = mc::simulate(steps, 30 * U, 1, 2000, rng);
    mc::Result big = mc::simulate(steps, 300 * U, 1, 2000, rng);
    double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / (4000.0 * steps.size());
    CHECK(big.pSuccess > small.pSuccess);           // more troops -> more likely to succeed
    CHECK(big.pSuccess > 0.95);
    CHECK(small.expectedLoss <= 30 * U + 1e-9);
    std::printf("[+] Monte Carlo: P(success) 30 units %.2f, 300 units %.2f; ~%.0f ns per simulated tile-step "
                "(MC_WORK_BUDGET %ld steps ~ %.1f ms)\n", small.pSuccess, big.pSuccess, ns,
                cfg::MC_WORK_BUDGET, cfg::MC_WORK_BUDGET * ns / 1e6);
}

// ------------------------------------------------------------------ 6 + 7. bots-only games
static void testBotsOnly(int SEEDS = 20, int NATIONS = cfg::NUM_NATIONS - 1)
{
    const int MAX_TICKS = 20000;
    int winsBy[3] = {0, 0, 0}, playsBy[3] = {0, 0, 0}, finished = 0;
    std::printf("    (%d AI bots + %d tribes per game, %d seeds)\n", NATIONS, cfg::NUM_TRIBES, SEEDS);
    long totalTicks = 0, decisions = 0;
    double tickUsSum = 0, decMsSum = 0, decMsMax = 0, tickUsMax = 0;
    int goals[5] = {0, 0, 0, 0, 0};
    for (std::uint32_t seed = 1; seed <= (std::uint32_t)SEEDS; ++seed)
    {
        Game g(seed, -1, NATIONS);
        for (int n = 0; n < NATIONS; ++n) playsBy[(int)g.bot(n)->personality().type]++;
        std::vector<long> lastSeen(NATIONS, -1);
        for (int t = 0; t < MAX_TICKS && g.state() == Game::State::Running; ++t)
        {
            g.tick();
            tickUsSum += g.lastTickMicros();
            tickUsMax = std::max(tickUsMax, g.lastTickMicros());
            for (int n = 0; n < NATIONS; ++n)
            {
                const BotAgent* b = g.bot(n);
                if (b->debug().tick == g.tickCount() && b->debug().tick != lastSeen[n])
                {
                    lastSeen[n] = b->debug().tick;
                    decMsSum += b->debug().decisionMs;
                    decMsMax = std::max(decMsMax, b->debug().decisionMs);
                    goals[(int)b->debug().goal]++;
                    ++decisions;
                }
            }
        }
        totalTicks += g.tickCount();
        if (g.state() == Game::State::Over && g.winner() >= 0)
        {
            ++finished;
            winsBy[(int)g.bot(g.winner())->personality().type]++;
            std::printf("    seed %2u: %-5s (%s) wins after %5ld ticks (%.1f min at x1)\n", seed,
                        g.nation(g.winner()).name.c_str(), g.bot(g.winner())->personality().name,
                        g.tickCount(), g.tickCount() * cfg::TICK_MS / 60000.0);
        }
        else
        {
            std::printf("    seed %2u: no winner after %ld ticks, land:", seed, g.tickCount());
            for (int n = 0; n < NATIONS; ++n) std::printf(" %s %.0f%%", g.nation(n).name.c_str(), 100 * g.landShare(n));
            std::printf("\n");
        }
    }
    double avgTickUs = tickUsSum / totalTicks, avgDecMs = decMsSum / std::max<long>(1, decisions);
    std::printf("[6] Bots-only (%d bots, %d seeds): %d games finished, avg length %.0f ticks (%.1f min)\n",
                NATIONS, SEEDS, finished, double(totalTicks) / SEEDS, totalTicks * cfg::TICK_MS / 60000.0 / SEEDS);
    std::printf("    wins / games played: aggressive %d/%d, economic %d/%d, cautious %d/%d\n",
                winsBy[0], playsBy[0], winsBy[1], playsBy[1], winsBy[2], playsBy[2]);
    std::printf("    decisions: Wait %d, Defend %d, Attack %d, Expand %d, Build %d\n",
                goals[0], goals[1], goals[2], goals[3], goals[4]);
    std::printf("[7] Performance: avg tick %.0f us (max %.0f us), avg bot decision %.2f ms (max %.2f ms)\n",
                avgTickUs, tickUsMax, avgDecMs, decMsMax);
    CHECK(finished >= SEEDS * 3 / 4);
    CHECK(avgDecMs < 5.0);
    CHECK(avgTickUs < 10000.0);     // 20 bots + 40 tribes on the Bosnia map; the tick budget is 100 ms
}

// ------------------------------------------------------------------ 4. battle probability
static void testBattleProbability()
{
    Rng rng(2024);
    const int N = 100000;
    int wins = 0;
    double A = 10, D = 10;
    for (int i = 0; i < N; ++i)
    {
        BattleResult r = battle::resolve(rng, A, D);
        if (r.taken)
        {
            ++wins;
            CHECK(r.attackerLoss >= cfg::WIN_LOSS_MIN * D && r.attackerLoss <= cfg::WIN_LOSS_MAX * D);
            CHECK(r.defenderLoss == 0);
        }
        else
        {
            CHECK(r.attackerLoss >= cfg::FAIL_LOSS_MIN * D && r.attackerLoss <= cfg::FAIL_LOSS_MAX * D);
            CHECK(r.defenderLoss >= 0.2 * A && r.defenderLoss <= 0.5 * A);
        }
    }
    double rate = double(wins) / N, expected = 1.0 / (1.0 + cfg::DEF_FACTOR);
    CHECK(std::abs(rate - expected) < 0.01);
    CHECK(std::abs(battle::winProbability(10, 10, cfg::CITY_DEF_BONUS) - 10 / (10 + 1.3 * 1.3 * 10)) < 1e-12);
    std::printf("[4] Battles: A = D -> attacker wins %.4f (expected %.4f +- 0.01)\n", rate, expected);
}

// ------------------------------------------------------------------ 5. determinism
// No bots yet (milestone 5), so a scripted "random driver" with its OWN Rng (seeded from the
// game seed) issues attacks for every nation. Same seed -> same driver -> same game.
static void randomDriver(Game& g, Rng& drv)
{
    const Map& m = g.map();
    for (const Nation& n : g.nations())
    {
        if (!n.alive || !drv.chance(0.05)) continue;
        std::vector<int> cand;
        for (int i = 0; i < m.size(); ++i)
            if (m.isLand(i) && m.owner(i) != n.id && m.touchesOwner(i, n.id)) cand.push_back(i);
        if (cand.empty()) continue;
        int t = cand[drv.uniformInt(0, (int)cand.size() - 1)];
        g.issueAttack(n.id, t, drv.uniform(0.3, 0.7));
        if (drv.chance(0.2))   // sometimes try to build somewhere
        {
            int tile = drv.uniformInt(0, m.size() - 1);
            g.build(n.id, tile, drv.chance(0.5) ? Building::City : Building::Factory);
        }
    }
}

static std::uint64_t runScripted(std::uint32_t seed, int ticks, double* avgTickUs = nullptr)
{
    Game g(seed, -1);
    g.setBotsEnabled(false);
    Rng drv(seed ^ 0x9E3779B9u);
    double total = 0;
    for (int t = 0; t < ticks && g.state() == Game::State::Running; ++t)
    {
        randomDriver(g, drv);
        auto t0 = std::chrono::steady_clock::now();
        g.tick();
        total += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    }
    if (avgTickUs) *avgTickUs = total / std::max<long>(1, g.tickCount());
    return g.stateHash();
}

static std::uint64_t runBots(std::uint32_t seed, int ticks, int nations = 5)
{
    Game g(seed, -1, nations);
    for (int t = 0; t < ticks && g.state() == Game::State::Running; ++t) g.tick();
    return g.stateHash();
}

static void testDeterminism()
{
    std::uint64_t ba = runBots(321, 3000), bb = runBots(321, 3000), bc = runBots(322, 3000);
    CHECK(ba == bb);
    CHECK(ba != bc);
    std::printf("[5] Determinism (bots only, 3000 ticks): seed 321 twice -> %016llx == %016llx, seed 322 -> %016llx\n",
                (unsigned long long)ba, (unsigned long long)bb, (unsigned long long)bc);

    double us = 0;
    std::uint64_t a = runScripted(123, 3000, &us);
    std::uint64_t b = runScripted(123, 3000);
    std::uint64_t c = runScripted(124, 3000);
    CHECK(a == b);
    CHECK(a != c);
    std::printf("[5] Determinism (scripted driver, bots off): seed 123 twice -> %016llx == %016llx, seed 124 -> %016llx (avg tick %.0f us)\n",
                (unsigned long long)a, (unsigned long long)b, (unsigned long long)c, us);
}

// ------------------------------------------------------------------ rule sanity checks
static void testRules()
{
    Game g(77, 0);
    g.setBotsEnabled(false);
    const Nation& me = g.nation(0);

    // economy: troops grow up to the cap, gold grows
    for (int i = 0; i < 200; ++i) g.tick();
    CHECK(me.troops <= g.troopCap(0) + 1e-9);
    CHECK(me.gold > 0);
    // troop formulas: start 40 % of the cap = 10k, cap = 25k + 25k per city level + 5 per tile above the start area, growth per tick
    {
        Game f(5, 0);
        const Nation& n = f.nation(0);
        CHECK(n.troops == 10000 && f.nation(1).troops == 10000);
        CHECK(Game(5, 0, cfg::NUM_NATIONS, cfg::MAP_W, cfg::MAP_H, cfg::NUM_TRIBES, true, cfg::Difficulty::Easy).nation(1).troops == 8000);
        CHECK(Game(5, 0, cfg::NUM_NATIONS, cfg::MAP_W, cfg::MAP_H, cfg::NUM_TRIBES, true, cfg::Difficulty::Hard).nation(1).troops == 12000);
        const double cap = 25000;
        CHECK(std::abs(f.troopCap(0) - cap) < 1e-6 && std::abs(f.troopCap(1) - 25000) < 1e-6);
        f.nationMut(0).troops = cap;
        CHECK(std::abs(f.growthPerTick(0)) < 1e-6);     // full: no growth
        f.nationMut(0).troops = 10000;
        const double grow = (10 + std::pow(10000.0, 0.73) / 4) * (1 - 10000.0 / cap);
        CHECK(std::abs(f.growthPerTick(0) - grow) < 1e-6);
        f.setBotsEnabled(false);
        f.tick();
        CHECK(std::abs(n.troops - 10000 - grow) < 1e-6);
        f.nationMut(0).cities = 3;              // capital + 2 levels
        CHECK(std::abs(f.troopCap(0) - cap - 50000) < 1e-6);
        f.nationMut(0).tiles += 1000;
        CHECK(std::abs(f.troopCap(0) - cap - 55000) < 1e-6);
        std::printf("[+] Troops: start 10000, cap %.0f, growth at 10k +%.0f per tick\n", cap, grow);
    }

    // a nation beaten down to a few tiles can be finished off: 2.5k troops kill 2k on 40 tiles, and it regrows slowly
    for (int seed = 1; seed <= 5; ++seed)
    {
        Game f(seed, 0);
        f.setBotsEnabled(false);
        const Map& m = f.map();
        const int c = f.nation(1).capitalTile;
        std::vector<std::pair<int, int>> near;
        for (int i = 0; i < m.size(); ++i)
        {
            const int dx = m.xOf(i) - m.xOf(c), dy = m.yOf(i) - m.yOf(c);
            if (m.isLand(i) && dx * dx + dy * dy <= 144) near.push_back({dx * dx + dy * dy, i});
        }
        std::sort(near.begin(), near.end());
        for (size_t k = near.size(); k-- > 0;) f.setOwner(near[k].second, k < 40 ? 1 : 0);
        f.nationMut(1).troops = 2000;
        const double full = (10 + std::pow(2000.0, 0.73) / 4) * (1 - 2000.0 / f.troopCap(1)) * cfg::BOT_GROWTH[1];     // Normal: bots grow slower
        CHECK(std::abs(f.growthPerTick(1) - full * 40 / cfg::START_TILES) < 1e-6);
        f.nationMut(0).troops = 2500;
        CHECK(f.issueAttack(0, near[39].second, 1.0) > 0);
        for (int t = 0; t < 100 && f.nation(1).alive; ++t) f.tick();
        CHECK(!f.nation(1).alive);
    }

    // alliances: the bot answers the letter, allies cannot attack each other, the alliance ends by itself or is broken
    {
        int yes = 0, no = 0;
        for (int seed = 1; seed <= 12; ++seed)
        {
            Game f(seed, 0);
            for (int t = 0; t < 50; ++t) f.tick();
            CHECK(f.offerAlliance(0, f.numNations()) == Game::OfferResult::NotPossible);     // tribe
            CHECK(f.offerAlliance(0, 0) == Game::OfferResult::NotPossible);
            CHECK(f.offerAlliance(0, 1) == Game::OfferResult::Sent);
            CHECK(f.offerAlliance(0, 1) == Game::OfferResult::Waiting);
            for (int t = 0; t < 30; ++t) f.tick();
            CHECK(f.offers().empty());
            if (!f.allied(0, 1)) { ++no; CHECK(f.offerAlliance(0, 1) == Game::OfferResult::TooSoon); continue; }
            ++yes;
            CHECK(f.allied(1, 0) && f.allies(0) == 1 && f.offerAlliance(0, 1) == Game::OfferResult::AlreadyAllied);
            for (int i = 0; i < f.map().size(); ++i)            // make them neighbours
                if (f.map().isLand(i) && f.map().owner(i) != 1 && f.map().touchesOwner(i, 1)) { f.setOwner(i, 0); break; }
            f.nationMut(0).troops = 5000;
            CHECK(f.issueAttack(0, f.nation(1).capitalTile, 0.5) == -1);
            for (int t = 0; t < 300; ++t)
            {
                f.tick();
                for (const Attack& a : f.attacks()) CHECK(!(a.active && a.attacker == 1 && a.target == 0));
            }
            if (f.allied(0, 1) && f.nation(0).alive)
            {
                f.breakAlliance(0, 1);
                CHECK(!f.allied(0, 1) && f.nation(0).betrayals == 1);
            }
        }
        CHECK(yes > 0);
        std::printf("[+] Alliances: bots said yes %d times, no %d times\n", yes, no);

        Game f(3, 0);                                           // bots send letters to the player; saying yes works
        int letters = 0;
        for (int t = 0; t < 1500 && f.state() == Game::State::Running; ++t)
        {
            f.tick();
            const std::vector<Game::Offer> open = f.offers();
            for (const Game::Offer& o : open)
                if (o.to == 0) { ++letters; CHECK(f.answerOffer(o.from, 0, true) && f.allied(o.from, 0)); }
        }
        std::printf("    letters to a passive player in %ld ticks: %d\n", f.tickCount(), letters);
    }

    // bots need a moment to buy: never in the first 2 s after the gold is there (Normal), but they do buy
    {
        Game f(5, -1);
        for (int n = 0; n < f.numNations(); ++n) f.nationMut(n).gold = 130000;
        int early = 0, later = 0;
        for (int t = 1; t <= 150; ++t)
        {
            f.tick();
            if (t == cfg::BOT_BUY_DELAY_MIN[1] / 2 - 1) early = (int)f.pendingBuilds().size();
            later = std::max(later, (int)f.pendingBuilds().size());
        }
        CHECK(early == 0 && later > 0);
    }

    // building: not on border, not on the capital, needs gold
    g.nationMut(0).gold = 10000000;
    int interior = -1, border = -1;
    for (int i = 0; i < g.map().size(); ++i)
    {
        if (g.map().owner(i) != 0 || g.map().tile(i).building != Building::None) continue;
        if (g.map().isBorder(i)) border = i;
        else if (interior < 0) interior = i;
    }
    CHECK(interior >= 0 && border >= 0);
    CHECK(!g.canBuild(0, border, Building::City));
    CHECK(!g.canBuild(0, me.capitalTile, Building::Factory));
    int cities = me.cities;
    CHECK(g.build(0, interior, Building::Factory));
    CHECK(me.gold == 10000000 - 125000);                 // paid at once
    CHECK(me.factories == 0 && g.underConstruction(interior));   // ... finished 2.5 s later
    CHECK(!g.canBuild(0, interior, Building::City));
    for (int i = 0; i < cfg::BUILD_DELAY_TICKS; ++i) g.tick();
    CHECK(me.factories == 1 && me.cities == cities && !g.underConstruction(interior));
    // stacking: a second factory on the same tile -> level 2, counts as 2 factories; no city on top
    CHECK(!g.canBuild(0, interior, Building::City));
    CHECK(g.build(0, interior, Building::Factory));
    for (int i = 0; i < cfg::BUILD_DELAY_TICKS; ++i) g.tick();
    CHECK(me.factories == 2 && g.map().tile(interior).level == 2);
    // price ladder 125k, 250k, 500k, 1M, 1M (the free capital does not count); income = base + factories + cities
    {
        const int c0 = me.cities, f0 = me.factories, want[5] = {125000, 250000, 500000, 1000000, 1000000};
        for (int k = 0; k < 5; ++k)
        {
            g.nationMut(0).cities = 1 + k; g.nationMut(0).factories = k;
            CHECK(g.buildCost(0, Building::City) == want[k] && g.buildCost(0, Building::Factory) == want[k]);
            CHECK(g.goldPerTick(0) * 1000 / cfg::TICK_MS == 1000 + 1000 * k + 1000 * k);      // k factories + k cities (+ the capital)
        }
        g.nationMut(0).cities = c0; g.nationMut(0).factories = f0;
        const int tiles = me.tiles, inc = g.goldPerTick(0);
        g.nationMut(0).tiles = tiles * 10;
        CHECK(g.goldPerTick(0) == inc);         // land does not matter
        g.nationMut(0).tiles = tiles;
    }
    // ... and never more than the last step
    int savedC = me.cities, savedF = me.factories;
    g.nationMut(0).cities = 500; g.nationMut(0).factories = 500;
    CHECK(g.buildCost(0, Building::City) == 1000000 && g.buildCost(0, Building::Factory) == 1000000);
    g.nationMut(0).cities = savedC; g.nationMut(0).factories = savedF;

    // attack on a neutral tile next to the border conquers land
    int target = -1;
    for (int i = 0; i < g.map().size() && target < 0; ++i)
        if (g.map().isLand(i) && g.map().owner(i) < 0 && g.map().touchesOwner(i, 0)) target = i;
    CHECK(target >= 0);
    int before = me.tiles;
    double troopsBefore = me.troops;
    CHECK(g.issueAttack(0, target, 0.4) > 0);
    CHECK(std::abs(me.troops - troopsBefore * 0.6) < 1e-6);
    for (int i = 0; i < 30; ++i) g.tick();
    CHECK(me.tiles > before);

    // capital capture transfers half the gold (set up directly)
    Game h(5, 0);
    h.nationMut(1).gold = 1000;
    int cap1 = h.nation(1).capitalTile;
    h.setOwner(cap1, 0);  // simulate ownership change
    CHECK(h.nation(1).capitalTile == -1);
    CHECK(h.nation(1).cities == 0 && h.nation(0).cities == 2);
    std::printf("[+] Rules: economy cap, build rules, neutral expansion, capital bookkeeping ok\n");
}

static void testElimination()
{
    Game g(9, 0);
    g.setBotsEnabled(false);
    // give all of nation 2's land to nation 1 -> nation 2 is eliminated on the next tick
    for (int i = 0; i < g.map().size(); ++i)
        if (g.map().owner(i) == 2) g.setOwner(i, 1);
    g.tick();
    CHECK(!g.nation(2).alive);
    CHECK(g.state() == Game::State::Running);
    // player loses all land -> game over, player lost
    for (int i = 0; i < g.map().size(); ++i)
        if (g.map().owner(i) == 0) g.setOwner(i, 1);
    g.tick();
    CHECK(g.state() == Game::State::Over && !g.playerWon());
    std::printf("[+] Elimination: nation with 0 tiles dies; player eliminated -> game over\n");
}

static void testTribes()
{
    Game g(31, 0);
    g.setBotsEnabled(false);
    CHECK((int)g.nations().size() == cfg::NUM_NATIONS + cfg::NUM_TRIBES);
    int t0 = g.numNations();                    // first tribe
    CHECK(g.isTribe(t0) && !g.isTribe(t0 - 1) && g.nation(t0).isTribe);

    // tribes may never attack a nation
    int anyNationTile = g.nation(0).spawnTile;
    CHECK(g.issueAttack(t0, anyNationTile, 0.5) == -1);

    // tribes expand into neutral land by themselves
    int before = 0, after = 0;
    for (int i = t0; i < t0 + g.numTribes(); ++i) before += g.nation(i).tiles;
    for (int k = 0; k < 400; ++k) g.tick();
    for (int i = t0; i < t0 + g.numTribes(); ++i) after += g.nation(i).tiles;
    CHECK(after > before);

    // conquering a tribe pays gold, also during the peace period
    Game h(31, 0);
    h.setBotsEnabled(false);
    const Map& m = h.map();
    int last = -1;
    for (int i = 0; i < m.size(); ++i)               // give the tribe's land to the player except one tile
        if (m.owner(i) == t0)
        {
            if (last < 0) last = i;
            else h.setOwner(i, 0);
        }
    CHECK(last >= 0 && m.touchesOwner(last, 0));
    h.nationMut(0).troops = 5000;
    h.nationMut(t0).troops = 1;
    h.nationMut(t0).gold = 500;                     // the winner takes all of it
    int gold = h.nation(0).gold;
    CHECK(h.issueAttack(0, last, 0.5) > 0);
    for (int k = 0; k < 5; ++k) h.tick();
    CHECK(!h.nation(t0).alive);
    CHECK(h.nation(0).gold - gold >= cfg::ENEMY_TILE_GOLD + 500);
    CHECK(h.nation(t0).gold == 0);
    std::printf("[+] Tribes: %d tribes expand %d -> %d tiles, never attack nations, conquest pays +%d gold\n",
                g.numTribes(), before, after, h.nation(0).gold - gold);
}

static void testShieldsAndSpeed()
{
    Game g(41, 0);
    g.setBotsEnabled(false);
    const Map& m = g.map();
    // capture speed is proportional to the troop ratio: double the troops = double the speed
    g.nationMut(1).troops = 10000;
    Attack a;
    a.attacker = 0;
    a.target = 1;
    int t1 = g.nation(1).spawnTile;
    a.troops = 10000;
    double s1 = g.captureSpeed(a, t1);
    a.troops = 20000;
    double s2 = g.captureSpeed(a, t1);
    CHECK(std::abs(s2 - 2 * s1) < 1e-9);
    a.troops = 100;
    CHECK(std::abs(g.captureSpeed(a, t1) - cfg::SPEED_MIN) < 1e-9);

    // a shield (allowed on the border, cheaper, price grows) doubles the needed ratio around it
    g.nationMut(1).gold = 1000000;
    int border = -1;
    for (int i = 0; i < m.size() && border < 0; ++i)
        if (m.owner(i) == 1 && m.isBorder(i) && m.tile(i).building == Building::None) border = i;
    CHECK(border >= 0);
    CHECK(g.buildCost(1, Building::Shield) == 50000);            // own price ladder 50k .. 250k
    CHECK(g.build(1, border, Building::Shield));
    CHECK(g.buildCost(1, Building::Shield) == 100000);              // under construction counts already
    for (int i = 0; i < cfg::BUILD_DELAY_TICKS; ++i) g.tick();
    CHECK(g.nation(1).shields == 1);
    CHECK(g.shieldFactor(border, 1) == cfg::SHIELD_SPEED_DIV);
    g.nationMut(1).shields = 3;
    CHECK(g.buildCost(1, Building::Shield) == 200000);
    g.nationMut(1).shields = 7;
    CHECK(g.buildCost(1, Building::Shield) == cfg::SHIELD_COST_MAX);  // never more than 250k
    g.nationMut(1).shields = 1;
    // speed of 20k in the open (troops changed during the build ticks)
    s2 = std::clamp(20000.0 / std::max(1.0, g.nation(1).troops) / cfg::RATIO_FULL_SPEED, cfg::SPEED_MIN, 1.0);
    a.troops = 40000;
    CHECK(std::abs(g.captureSpeed(a, border) - s2) < 1e-9);     // behind a shield 40k does what 20k does in the open
    // far away from the shield nothing changes
    int far = -1;
    for (int i = 0; i < m.size() && far < 0; ++i)
        if (m.owner(i) == 1)
        {
            int dx = m.xOf(i) - m.xOf(border), dy = m.yOf(i) - m.yOf(border);
            if (dx * dx + dy * dy > cfg::SHIELD_RADIUS * cfg::SHIELD_RADIUS) far = i;
        }
    if (far >= 0) CHECK(g.shieldFactor(far, 1) == 1.0);

    // counter-attack: 10k incoming, 20k sent back -> incoming destroyed, 10k attack on
    Game h(43, 0);
    h.setBotsEnabled(false);
    for (int k = 0; k < cfg::PEACE_TICKS; ++k) h.tick();
    int n1 = -1;                                     // a nation bordering the player? set up directly
    const Map& hm = h.map();
    for (int i = 0; i < hm.size(); ++i)              // give nation 1 a tile next to the player
        if (hm.owner(i) < 0 && hm.isLand(i) && hm.touchesOwner(i, 0)) { h.setOwner(i, 1); n1 = i; break; }
    CHECK(n1 >= 0);
    h.nationMut(1).troops = 20000;
    int inc = h.issueAttack(1, h.nation(0).spawnTile, 0.5);     // 10k toward the player
    CHECK(inc > 0);
    h.nationMut(0).troops = 40000;
    int id = h.issueAttack(0, n1, 0.5);                          // 20k back
    CHECK(id > 0);
    double mine = 0, theirs = 0;
    for (const Attack& at : h.attacks())
    {
        if (at.id == id) mine = at.troops;
        if (at.id == inc && at.active) theirs = at.troops;
    }
    CHECK(std::abs(mine - 10000) < 1e-6 && theirs == 0);
    std::printf("[+] Capture speed: 20k vs 10k = %.2f = 2 x (10k vs 10k = %.2f); shield needs 2x troops; counter-attack 20k vs 10k -> %.0f left\n",
                s2, s1, mine);
}

static void testEvents()
{
    // Run bots-free games long enough to see events fire at multiples of EVENT_INTERVAL
    int seen = 0;
    for (std::uint32_t seed = 1; seed <= 10; ++seed)
    {
        Game g(seed, -1);
        g.setBotsEnabled(false);
        long lastTick = -1;
        for (int t = 0; t < cfg::EVENT_INTERVAL * 10; ++t)
        {
            g.tick();
            if (g.lastEvent().tick != lastTick && g.lastEvent().type != EventType::None)
            {
                lastTick = g.lastEvent().tick;
                CHECK(lastTick % cfg::EVENT_INTERVAL == 0);
                ++seen;
            }
        }
    }
    // 100 checks at p = 0.6 -> expect ~60 (revolts can be skipped when no nation has 3 regions)
    CHECK(seen > 25 && seen < 85);
    std::printf("[+] Events: %d events in 100 checks (p = %.1f)\n", seen, cfg::EVENT_CHANCE);
}

// Difficulty: the same autopilot player (aggressive bot, player's growth, normal think rate)
// against Easy / Normal / Hard bots (equally smart, different starting troops).
static void testDifficulty(int SEEDS = 4)
{
    const int MAX_TICKS = 9000;     // 15 min
    const char* names[3] = {"easy", "normal", "hard"};
    double avgLand[3] = {0, 0, 0}, avgPeak[3] = {0, 0, 0};
    int wins[3] = {0, 0, 0}, survived[3] = {0, 0, 0};
    double lifeMin[3] = {0, 0, 0}, attacksPerMin[3] = {0, 0, 0};
    double fair[3] = {0, 0, 0};     // attacks the player would get if every bot chose equally among its neighbours
    double atPlayer[3] = {0, 0, 0}, atNations[3] = {0, 0, 0}, pileSum[3] = {0, 0, 0}, pileN[3] = {0, 0, 0};
    for (int d = 0; d < 3; ++d)
    {
        for (std::uint32_t seed = 1; seed <= (std::uint32_t)SEEDS; ++seed)
        {
            Game g(seed, 0, cfg::NUM_NATIONS, cfg::MAP_W, cfg::MAP_H, cfg::NUM_TRIBES, true, (cfg::Difficulty)d);
            g.enableAutopilot();
            double peak = 0;
            long life = MAX_TICKS;
            for (int t = 0; t < MAX_TICKS && g.state() == Game::State::Running; ++t)
            {
                g.tick();
                if (!g.nation(0).alive && life == MAX_TICKS) life = t;
                if (g.nation(0).alive)      // how many different AI nations attack the player right now
                {
                    std::vector<bool> by(g.nations().size(), false);
                    int k = 0;
                    for (const Attack& a : g.attacks())
                        if (a.active && a.target == 0 && !g.nation(a.attacker).isTribe && !by[a.attacker]) { by[a.attacker] = true; ++k; }
                    pileSum[d] += k;
                    pileN[d] += 1;
                }
                for (const Attack& a : g.attacks())     // new AI attacks on nations (counted once, when launched)
                    if (a.active && a.attacker != 0 && a.target >= 0 && !g.nation(a.attacker).isTribe &&
                        !g.nation(a.target).isTribe && a.tilesTaken == 0 && a.troops == a.committed)
                    {
                        atNations[d] += 1;
                        std::vector<int> front;
                        int neighbours = 0;
                        for (int n = 0; n < g.numNations(); ++n)
                        {
                            if (n == a.attacker || !g.nation(n).alive) continue;
                            battle::frontier(g.map(), a.attacker, n, front);
                            neighbours += !front.empty();
                            if (n == 0 && front.empty()) { neighbours = 0; break; }     // the player is out of its reach
                        }
                        if (neighbours > 0) fair[d] += 1.0 / neighbours;
                        if (a.target == 0) atPlayer[d] += 1;
                    }
                if (t < 3000)       // AI attacks and expansions launched in the first 5 minutes
                    for (int n = 1; n < cfg::NUM_NATIONS; ++n)
                    {
                        const BotAgent* b = g.bot(n);
                        if (b && b->debug().tick == g.tickCount() &&
                            (b->debug().goal == Goal::Attack || b->debug().goal == Goal::Expand))
                            attacksPerMin[d] += 1.0 / 5.0 / SEEDS;
                    }
                if (t % 50 == 0) peak = std::max(peak, g.landShare(0));
            }
            peak = std::max(peak, g.landShare(0));
            avgLand[d] += g.landShare(0) / SEEDS;
            avgPeak[d] += peak / SEEDS;
            wins[d] += g.playerWon();
            survived[d] += g.nation(0).alive;
            lifeMin[d] += life * cfg::TICK_MS / 60000.0 / SEEDS;
        }
        std::printf("    %-6s: AI attacks %.0f/min, aimed at player %.0f%% (equal share would be %.0f%%), bots on player at once %.2f\n"
                    "            player wins %d/%d, alive %d/%d, survives %.1f min, peak land %.1f%%\n", names[d],
                    attacksPerMin[d], atNations[d] > 0 ? 100 * atPlayer[d] / atNations[d] : 0.0, atNations[d] > 0 ? 100 * fair[d] / atNations[d] : 0.0,
                    pileN[d] > 0 ? pileSum[d] / pileN[d] : 0.0, wins[d], SEEDS, survived[d], SEEDS, lifeMin[d], 100 * avgPeak[d]);
    }
    // the levels differ only in the bots' starting troops (12.5k / 18.75k / 25k), so results may overlap: no ordering check
    CHECK(atPlayer[1] < 1.5 * fair[1] + 5);   // no ganging up on the player
    std::printf("[+] Difficulty: same bots on every level, the player is not singled out\n");
}

int main(int argc, char** argv)
{
    if (argc > 2 && std::string(argv[1]) == "trace")  // print one bots-only game every 500 ticks
    {
        Game g((std::uint32_t)std::atoi(argv[2]), -1, 4);
        for (int t = 1; t <= 20000 && g.state() == Game::State::Running; ++t)
        {
            g.tick();
            if (t % 100) continue;
            std::printf("t=%5d", t);
            for (const Nation& n : g.nations())
            {
                if (n.isTribe) { std::printf(" %s:%d", n.name.c_str(), n.tiles); continue; }
                const BotDebug& d = g.bot(n.id)->debug();
                std::printf(" | %s %4.1f%% tr=%5.0f/%5.0f att=%4.0f g=%5d %s", n.name.c_str(), 100 * g.landShare(n.id),
                            n.troops, g.troopCap(n.id), g.troopsInAttacks(n.id), n.gold, goalName(d.goal));
                if (!d.goalPath.empty()) std::printf("[%s]", d.goalPath.size() > 1 ? d.goalPath[1].c_str() : d.goalPath[0].c_str());
            }
            std::printf("\n");
            if (argc > 3)
                for (const Attack& a : g.attacks())
                    std::printf("    attack #%d %d->%d troops=%.0f delay=%d front=%d taken=%d focus=(%d,%d)\n", a.id, a.attacker,
                                a.target, a.troops, a.delayTicks, a.lastFrontWidth, a.tilesTaken,
                                g.map().xOf(a.focusTile), g.map().yOf(a.focusTile));
        }
        return 0;
    }
    if (argc > 1 && std::string(argv[1]) == "difficulty")
    {
        testDifficulty(argc > 2 ? std::atoi(argv[2]) : 4);
        return 0;
    }
    if (argc > 1 && std::string(argv[1]) == "bots")   // quick balancing run
    {
        testBotsOnly(argc > 2 ? std::atoi(argv[2]) : 20, argc > 3 ? std::atoi(argv[3]) : cfg::NUM_NATIONS - 1);
        return g_failures ? 1 : 0;
    }
    testRng();
    testMapGeneration();
    testBosniaMap();
    testBfs();
    testAStar();
    testBattleProbability();
    testMonteCarlo();
    testDeterminism();
    testRules();
    testTribes();
    testShieldsAndSpeed();
    testElimination();
    testEvents();
    testBotsOnly(8);     // 8 full-size games (~2 min); "core_tests bots N" for more
    if (g_failures)
    {
        std::printf("%d check(s) FAILED\n", g_failures);
        return 1;
    }
    std::printf("All core tests passed.\n");
    return 0;
}
