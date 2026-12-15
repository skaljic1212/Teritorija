#pragma once
// All tunable constants of the game live here (spec sections 3 and 5).
// Change numbers here only; no magic numbers in the rest of the code.

namespace cfg
{
// ---------------------------------------------------------------- Map (3.1)
constexpr int MAP_W = 320;              // map width in tiles (Bosnia map: the country fills the width)
constexpr int MAP_H = 308;              // map height in tiles (keeps the real proportions)
constexpr int REGION_SIZE = 10;         // region block edge in tiles (nodes of the AI region graph)
constexpr int LAKES_MIN = 6;            // number of lakes generated (inclusive range)
constexpr int LAKES_MAX = 10;
constexpr int LAKE_RX_MIN = 5;          // lake ellipse x-radius range (tiles)
constexpr int LAKE_RX_MAX = 15;
constexpr int LAKE_RY_MIN = 4;          // lake ellipse y-radius range (tiles)
constexpr int LAKE_RY_MAX = 10;
constexpr double LAKE_NOISE = 0.25;     // +/- jitter of the ellipse equation -> ragged shores
constexpr int LAKE_MIN_TILES = 8;       // smaller water specks left by the noise become land
constexpr int LAND_ISLAND_MAX_PERCENT = 2; // cut-off land pieces up to 2 % of the map are flooded
constexpr int MAPGEN_MAX_TRIES = 100;   // regenerate if land is not connected

// ---------------------------------------------------------------- Tribes (added on request, not in spec)
// Gray "tribes": simple scripted nations without AI. They only expand into neutral land with a
// fixed rule, never attack anyone and never build. They save their gold, so conquering them pays.
constexpr int NUM_TRIBES = 60;          // gray tribes (40 -> 60 on request)
constexpr int TRIBE_START_TILES = 30;
constexpr double TRIBE_START_TROOPS = 60.0;
constexpr int TRIBE_SPAWN_MIN_DIST = 20;    // to every other spawn (relaxed if the map is crowded)
constexpr int TRIBE_THINK_INTERVAL = 20;    // ticks between two expansion orders (2 s)
constexpr double TRIBE_EXPAND_READY = 0.5;  // expand only with troops >= 50 % of the cap
constexpr double TRIBE_EXPAND_SHARE = 0.3;  // ... sending 30 % of them
constexpr int TRIBE_MAX_TILES = 250;        // tribes stop expanding at this size
constexpr int TRIBE_TILE_GOLD = 5;          // gold for every tribe tile conquered (halved with all income)

// ---------------------------------------------------------------- Nations (3.2)
constexpr int NUM_NATIONS = 21;         // player (id 0) + 20 AI bots (spec: 1 + 4; enlarged on request)
constexpr int START_TILES = 60;         // size of the starting blob
constexpr int SPAWN_MIN_DIST = 30;      // min Euclidean distance between spawns (tiles), relaxed if crowded
constexpr int SPAWN_PICK_MIN_DIST = 6;  // chosen start tile: no foreign land closer than this (tiles)
constexpr double START_TROOPS = 100.0;  // troops at game start (not in spec; tune)
constexpr int START_GOLD = 0;           // gold at game start

// ---------------------------------------------------------------- Simulation
constexpr int TICK_MS = 100;            // one game tick = 100 ms of game time

// ---------------------------------------------------------------- Economy (3.3), per tick
// troop recovery: 20 % slower than before (on request), the same for everyone
constexpr double BASE_GROWTH = 0.4;     // troops per tick for every nation (was 0.5)
constexpr double TILE_GROWTH = 0.016;   // troops per tick per owned tile (was 0.02)
constexpr double CITY_GROWTH = 0.8;     // troops per tick per city (capital counts as a city) (was 1.0)
constexpr double MAX_TROOPS_PER_TILE = 3.0; // troop cap = this * owned tiles
constexpr int GOLD_PER_TILE = 1;        // gold per tick = GOLD_PER_TILE * tiles / GOLD_TILE_DIVISOR ...
constexpr int GOLD_TILE_DIVISOR = 200;  // spec value 10; 100, then 200 on request (income halved)
constexpr double FACTORY_GOLD = 1.5;    // ... + FACTORY_GOLD per factory (was 3; income halved)
constexpr int CITY_COST = 500;          // gold
constexpr int FACTORY_COST = 400;       // gold
constexpr int BUILD_COST_MAX = 30000;   // a city or a factory never costs more than this
constexpr int SHIELD_COST = 400;        // shield (added on request): may stand on the border; its own price ladder:
constexpr int SHIELD_COST_STEP = 200;   //   400, 600, 800, 1000, 1000 ... (independent of cities and factories)
constexpr int SHIELD_COST_MAX = 1000;
constexpr int MAX_STACK = 99;           // cities / factories stacked on one tile (each counts as one building)
constexpr int BUILD_DELAY_TICKS = 5;    // a building is finished 0.5 s after it is ordered (paid at once)
constexpr int SHIELD_RADIUS = 8;        // tiles around a shield that it protects
constexpr double SHIELD_SPEED_DIV = 2.0; // protected tiles need twice the troop ratio for full capture speed
constexpr double BUILD_COST_GROWTH = 0.5; // each building of the same type owned raises the price by 50 % (spec: 0, added in balancing)

// ---------------------------------------------------------------- Attacks (3.4)
constexpr double FRONT_ADVANCE_P = 0.28;  // (was 0.14; doubled on request for faster games) share of the WHOLE shared border fought over per tick at MAX speed
constexpr double ENEMY_ADVANCE_MUL = 2.0; // against nations and tribes the front moves twice as fast as on neutral land
// Capture speed is proportional to the troop ratio (added on request): ratio = attack troops / defender troops.
// speed = clamp(ratio / (RATIO_FULL_SPEED * shield), SPEED_MIN, 1): double the troops = double the speed
// (10k vs 10k = 0.25, 20k vs 10k = 0.5, 40k vs 10k = 1 = max). Shielded tiles need twice the troops.
constexpr double RATIO_FULL_SPEED = 4.0;
constexpr double SPEED_MIN = 0.05;
constexpr double NEUTRAL_SPEED = 0.25;   // expansion into neutral land (no defenders), = speed at 1:1
constexpr double FRONT_NOISE = 2.0;      // random part of the front order (higher = rounder, less square)
constexpr int FRONT_MIN_TILES = 1;      // ... but at least this many tiles per tick
constexpr double NEUTRAL_COST = 2.0;    // troops to take one neutral tile
// Attrition (added on request): a fighting attack also loses this share of the troops it was
// launched with every tick (0.4 % = 4 %/s), so 10k shrink 10k -> 9k -> 8k ... and an attack lasts at most ~25 s.
constexpr double ATTACK_ATTRITION = 0.004;
constexpr double TROOP_SPEED = 2.0;     // tiles per tick (travel delay of an attack)
constexpr double CAPITAL_GOLD_LOOT = 0.5; // share of defender's gold taken with its capital
constexpr int PEACE_TICKS = 0;          // no peace period (was 600 = 60 s; switched off on request)

// ---------------------------------------------------------------- Battles (3.5.1)
constexpr double DEF_FACTOR = 1.3;      // P(take) = A / (A + DEF_FACTOR * D)
constexpr double CITY_DEF_BONUS = 1.3;  // city tiles defend with D * 1.3 (+30 %)
constexpr double WIN_LOSS_MIN = 0.5;    // attacker loss on success: U(0.5, 1.0) * D
constexpr double WIN_LOSS_MAX = 1.0;
constexpr double FAIL_LOSS_MIN = 1.0;   // attacker loss on failure: U(1.0, 1.5) * D
constexpr double FAIL_LOSS_MAX = 1.5;
constexpr double DEF_LOSS_MIN = 0.2;    // defender loss on failure: U(0.2, 0.5) * A
constexpr double DEF_LOSS_MAX = 0.5;

// ---------------------------------------------------------------- Random events (3.5.2)
constexpr int EVENT_INTERVAL = 300;     // ticks between event checks (~30 s)
constexpr double EVENT_CHANCE = 0.6;    // probability that a check fires an event
constexpr double W_REVOLT = 1.0;        // relative weights of the event types
constexpr double W_PLAGUE = 1.0;
constexpr double W_HARVEST = 1.0;
constexpr int REVOLT_MIN_REGIONS = 3;   // only nations with >= 3 regions can revolt
constexpr double PLAGUE_LOSS = 0.20;    // share of troops lost to plague
constexpr int HARVEST_GOLD = 300;
constexpr int EVENT_SHOW_MS = 3000;     // how long the GUI shows an event message

// ---------------------------------------------------------------- AI (5)
constexpr int BOT_THINK_INTERVAL = 5;   // a bot decides every 5 ticks; bot i thinks when tick % 5 == i % 5
constexpr double COST_SCALE = 20.0;     // A* edge cost into region = 1 + strength(region) / COST_SCALE
constexpr int MAX_CANDIDATES = 8;       // targets evaluated per decision
constexpr int MC_RUNS = 200;            // Monte Carlo simulations per (target, share)
constexpr int MC_RUNS_MIN = 40;         // lower bound when the decision budget forces fewer runs
constexpr double DECISION_BUDGET_MS = 5.0; // target max time of one bot decision
constexpr long MC_WORK_BUDGET = 400000; // simulated tile-steps per decision ~ DECISION_BUDGET_MS (calibrated in core_tests)
constexpr int MC_TILES_PER_REGION = 12; // corridor tiles to take when crossing one region (abstraction)
constexpr double SHARES[3] = {0.30, 0.50, 0.70}; // troop shares the bot evaluates
constexpr double TIME_DISCOUNT = 0.85;   // value of a target is multiplied by this per region of travel
constexpr double DEFEND_MIN_GAIN = 0.10; // recall an attack only if it lowers P(lose) by at least this
constexpr double DEFENSIVE_SHARE = 0.30;// max share while recovering from a threat
constexpr int DEFENSIVE_TICKS = 100;    // how long a bot stays careful after defending
// target values (EU formula)
constexpr double V_NEUTRAL_TILE = 1.0;
constexpr double V_ENEMY_TILE = 1.5;
constexpr double V_SHIELD = 10.0;     // value of capturing a shield tile
constexpr double V_FACTORY = 25.0;
constexpr double V_CITY = 40.0;
constexpr double V_CAPITAL = 80.0;

// ---------------------------------------------------------------- Win (3)
constexpr double WIN_LAND_SHARE = 0.8;  // 80 % of the land (spec value; was 0.6), or be the last real nation standing

// ---- Difficulty (only the AI changes; the rules for the player stay the same)
enum class Difficulty { Easy = 0, Normal = 1, Hard = 2 };
struct DifficultyParams
{
    int thinkInterval;          // ticks between two bot decisions (fewer decisions = fewer attacks)
    double attackReadyAdd;      // added to Personality::attackReady (bots wait for more troops)
    double temperatureMul;      // softmax temperature (higher = more random = "dumber" choices)
    double riskMul;             // RISK_PENALTY multiplier (higher = more timid)
    double mcRunsMul;           // Monte Carlo runs (fewer = worse estimates of P(success))
    double growthMul;           // troop growth of AI nations
    double tribeReady, tribeShare;  // tribes: expand at this share of the cap, with this share of troops
    double playerTargetMul;     // value of the player's land for the AI (< 1: bots prefer other targets)
};
constexpr DifficultyParams DIFFICULTY[3] = {
    {10, +0.15, 2.5, 2.0, 0.5, 0.85, 0.70, 0.20, 0.35},   // Easy: bots mostly fight each other
    { 5,  0.00, 1.0, 1.0, 1.0, 1.00, 0.50, 0.30, 1.00},   // Normal: the player is a target like any other
    { 3, -0.15, 0.4, 0.5, 1.5, 1.30, 0.40, 0.35, 1.00},   // Hard
};
// No dogpiling: a nation that is already attacked by k other nations is worth 1 / (1 + DOGPILE_K * k)
// as a target, so neighbours spread their attacks instead of all jumping on the weakest one.
constexpr double DOGPILE_K = 0.8;
} // namespace cfg
