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
// Start areas are circles with a slightly uneven edge, as if drawn by hand: the radius changes
// smoothly with the angle by up to START_WOBBLE_2 + START_WOBBLE_3 (2 and 3 bumps around).
constexpr double START_WOBBLE_2 = 0.06;
constexpr double START_WOBBLE_3 = 0.05;
constexpr int TRIBE_START_R2 = 14;           // free land needed around the spawn: dx^2 + dy^2 <= R2
constexpr int TRIBE_START_TILES = 37;
constexpr double TRIBE_START_TROOPS = 10000.0; // also their fixed troop cap: land gives a tribe nothing
constexpr int TRIBE_SPAWN_MIN_DIST = 20;    // to every other spawn (relaxed if the map is crowded)
constexpr int TRIBE_THINK_INTERVAL = 20;    // ticks between two expansion orders (2 s)
constexpr double TRIBE_EXPAND_READY = 0.2;  // pay for new land with troops down to 20 % of the start troops ...
constexpr int TRIBE_SPREAD_INTERVAL = 5;    // ... then keep spreading for free: every 5 ticks
constexpr double TRIBE_SPREAD_SHARE = 0.15; //     this share of the border, until no neutral land is left
constexpr double TRIBE_EXPAND_SHARE = 0.1;  // ... sending 10 % of them (more = they fill the map before the player can react)
constexpr int ENEMY_TILE_GOLD = 100;        // gold for every tile taken from a nation or a tribe

// ---------------------------------------------------------------- Nations (3.2)
constexpr int NUM_NATIONS = 21;         // player (id 0) + 20 AI bots (spec: 1 + 4; enlarged on request)
constexpr int START_R2 = 29;            // the same for a nation (radius about 5 tiles)
constexpr int START_TILES = 69;         // size of the starting area
constexpr int SPAWN_MIN_DIST = 30;      // min Euclidean distance between spawns (tiles), relaxed if crowded
constexpr int SPAWN_PICK_MIN_DIST = 6;  // chosen start tile: no foreign land closer than this (tiles)
constexpr double PLAYER_BASE_CAP = 25000.0; // base of the player's troop cap (bots: BOT_BASE_CAP); the game starts with START_SHARE of it
constexpr int START_GOLD = 0;           // gold at game start

// ---------------------------------------------------------------- Simulation
constexpr int TICK_MS = 100;            // one game tick = 100 ms of game time

// ---------------------------------------------------------------- Economy (3.3), per tick
// Troop cap = the base cap (25k; bots 17.5k / 25k / 30k by difficulty)
//   + CAP_PER_CITY per city level (the free capital does not count)
//   + CAP_PER_TILE per tile above the start area: 1 % of the map = ~2.5k, 10 % = ~25k = one city, all of it = ~250k.
constexpr double CAP_PER_CITY = 25000.0;
constexpr double CAP_PER_TILE = 5.0;
// Growth per tick = (GROWTH_BASE + troops ^ GROWTH_EXP / GROWTH_DIV) * (1 - troops / cap).
// Fastest at about 42 % of the cap, zero at the cap. The same for the player and the bots;
// tribes do not grow at all: they only have their TRIBE_START_TROOPS.
constexpr double GROWTH_BASE = 10.0;
constexpr double GROWTH_EXP = 0.73;
constexpr double GROWTH_DIV = 4.0;
// A nation smaller than its start area (START_TILES) grows slower: * tiles / START_TILES. Otherwise a nation
// beaten down to a few tiles would regrow a full army on them and could not be finished off.
// Income does not depend on land. Per second: 1000 for everyone + 1000 per factory + 1000 per city
// (simple sum; the free capital does not count as a city).
constexpr int BASE_INCOME = 100;        // gold per tick for every living nation and tribe
constexpr int FACTORY_INCOME = 100;     // gold per tick per factory
constexpr int CITY_INCOME = 100;        // gold per tick per city level
constexpr int GOLD_MAX = 1000000000;    // keeps gold inside int
// price of a city / factory: 125k, 250k, 500k, then always 1M (each type has its own counter;
// the free capital does not count)
constexpr int BUILD_COSTS[] = {125000, 250000, 500000, 1000000};
constexpr int BUILD_COST_STEPS = 4;
constexpr int SHIELD_COST = 50000;      // shield: may stand on the border; its own price ladder:
constexpr int SHIELD_COST_STEP = 50000; //   50k, 100k, 150k, 200k, then always 250k
constexpr int SHIELD_COST_MAX = 250000;
constexpr int MAX_STACK = 99;           // cities / factories stacked on one tile (each counts as one building)
constexpr int BUILD_DELAY_TICKS = 25;   // a building is finished 2.5 s after it is ordered (paid at once)
constexpr int SHIELD_RADIUS = 8;        // tiles around a shield that it protects
constexpr double SHIELD_SPEED_DIV = 2.0; // protected tiles need twice the troop ratio for full capture speed

// ---------------------------------------------------------------- Attacks (3.4)
constexpr double FRONT_ADVANCE_P = 0.28;  // (was 0.14; doubled on request for faster games) share of the WHOLE shared border fought over per tick at MAX speed
constexpr double ENEMY_ADVANCE_MUL = 2.0; // against nations and tribes the front moves twice as fast as on neutral land
// Capture speed is proportional to the troop ratio (added on request): ratio = attack troops / defender troops.
// speed = clamp(ratio / (RATIO_FULL_SPEED * shield), SPEED_MIN, 1): double the troops = double the speed
// (10k vs 10k = 0.25, 20k vs 10k = 0.5, 40k vs 10k = 1 = max). Shielded tiles need twice the troops.
constexpr double RATIO_FULL_SPEED = 4.0;
constexpr double SPEED_MIN = 0.05;
constexpr double NEUTRAL_SPEED = 0.4;    // expansion into neutral land (no defenders); was 0.25, faster start on request
constexpr double FRONT_NOISE = 2.0;      // random part of the front order (higher = rounder, less square)
constexpr int FRONT_MIN_TILES = 1;      // ... but at least this many tiles per tick
constexpr double NEUTRAL_COST = 25.0;   // troops to take one neutral tile (was 100, cheaper on request)
constexpr double TROOP_UNIT = 50.0;     // the AI weighs troops in this unit (minimum) ...
constexpr double UNITS_PER_TILE = 3.0;  // ... or in cap / tiles / 3: a loss hurts relative to the army the bot can have
// Attrition (added on request): a fighting attack also loses this share of the troops it was
// launched with every tick (0.27 % = 2.7 %/s), so an attack lasts at most ~37 s.
constexpr double ATTACK_ATTRITION = 0.004 / 1.5;
constexpr double TROOP_SPEED = 2.0;     // tiles per tick (travel delay of an attack)
constexpr double CAPITAL_GOLD_LOOT = 0.5; // share of defender's gold taken with its capital
constexpr int PEACE_TICKS = 0;          // no peace period (was 600 = 60 s; switched off on request)

// ---------------------------------------------------------------- Battles (3.5.1)
constexpr double DEF_FACTOR = 1.3;      // P(take) = A / (A + DEF_FACTOR * D)
constexpr double CITY_DEF_BONUS = 1.3;  // city tiles defend with D * 1.3 (+30 %)
constexpr double ATTACKER_LOSS_DIV = 1.5; // attacking troops die 1.5 times slower (on request; also in ATTACK_ATTRITION)
constexpr double WIN_LOSS_MIN = 0.5 / ATTACKER_LOSS_DIV;    // attacker loss on success: U(0.5, 1.0) * D / 1.5
constexpr double WIN_LOSS_MAX = 1.0 / ATTACKER_LOSS_DIV;
constexpr double FAIL_LOSS_MIN = 1.0 / ATTACKER_LOSS_DIV;   // attacker loss on failure: U(1.0, 1.5) * D / 1.5
constexpr double FAIL_LOSS_MAX = 1.5 / ATTACKER_LOSS_DIV;
constexpr double DEF_LOSS_MIN = 0.2;    // defender loss on failure: U(0.2, 0.5) * A
constexpr double DEF_LOSS_MAX = 0.5;

// ---------------------------------------------------------------- Alliances (added on request)
// Between the player and smart nations (not tribes, and not between two bots). Allies cannot attack each other.
constexpr int ALLIANCE_TICKS = 1800;        // an alliance lasts 3 minutes, then it can be made again
constexpr int OFFER_TICKS = 200;            // a request waits 20 s for an answer
constexpr int OFFER_ANSWER_MIN = 10;        // a bot answers after 1-2.5 s
constexpr int OFFER_ANSWER_MAX = 25;
constexpr int OFFER_AGAIN_TICKS = 150;      // after a refusal the same nation can be asked again in 15 s
constexpr int BOT_OFFER_INTERVAL = 100;     // each bot considers asking the player every 10 s ...
constexpr int BOT_OFFER_START = 300;        // ... not in the first 30 s
constexpr int BOT_OFFER_AGAIN_TICKS = 600;  // ... and at most once a minute
constexpr double BOT_OFFER_CHANCE = 0.3;
constexpr int BOT_OFFERS_MAX = 2;           // requests waiting for the player at the same time
// Value of an alliance for a bot (see BotAgent::allianceScore); P(yes) = 1 / (1 + exp(-(score - ALLY_YES) / ALLY_SOFT))
constexpr double ALLY_BASE = 0.2;
constexpr double ALLY_STRENGTH = 0.5;       // * share of the other one in our common army: strong friends are useful
constexpr double ALLY_THREAT = 0.35;        // * how hard I am attacked by others
constexpr double ALLY_LEADER_FROM = 0.25;   // do not help a nation with more than 25 % of the land ...
constexpr double ALLY_LEADER = 1.5;         // ... * share above it
constexpr double ALLY_PER_ALLY = 0.15;      // - for each ally the other one already has
constexpr double ALLY_PER_BETRAYAL = 0.3;   // - for each alliance it has broken
constexpr double ALLY_AT_WAR = 0.2;         // - if I am attacking it now
constexpr double ALLY_PERSONALITY = 0.1;    // cautious +, aggressive -
constexpr double ALLY_YES = 0.45;
constexpr double ALLY_SOFT = 0.08;

// ---------------------------------------------------------------- Random events (3.5.2)
constexpr int EVENT_INTERVAL = 300;     // ticks between event checks (~30 s)
constexpr double EVENT_CHANCE = 0.6;    // probability that a check fires an event
constexpr double W_REVOLT = 1.0;        // relative weights of the event types
constexpr double W_PLAGUE = 1.0;
constexpr double W_HARVEST = 1.0;
constexpr int REVOLT_MIN_REGIONS = 3;   // only nations with >= 3 regions can revolt
constexpr double PLAGUE_LOSS = 0.20;    // share of troops lost to plague
constexpr int HARVEST_GOLD = 25000;
constexpr int EVENT_SHOW_MS = 3000;     // how long the GUI shows an event message

// ---------------------------------------------------------------- AI (5)
// Human-like speed, per difficulty (Easy, Normal, Hard), in ticks of 0.1 s
constexpr int BOT_THINK_INTERVAL[3] = {15, 10, 6};  // a bot makes one decision about every 1.5 / 1 / 0.6 s (+-30 %)
constexpr int BOT_BUY_DELAY_MIN[3] = {30, 20, 10};  // time from "I have the gold" to the order of a building ...
constexpr int BOT_BUY_DELAY_MAX[3] = {80, 60, 30};  // ... random up to this; half of it for a shield under attack
constexpr int READY_HORIZON = 300;      // "ready" compares troops with what the bot can have in 30 s, not with a cap it would take minutes to fill
constexpr double EXPAND_READY = 0.15;   // below its attackReady a bot still takes neutral land with troops >= 15 % of the cap
constexpr double COST_SCALE = 20.0 * TROOP_UNIT;     // A* edge cost into region = 1 + strength(region) / COST_SCALE
constexpr int MAX_CANDIDATES = 8;       // targets evaluated per decision
constexpr int MC_RUNS = 200;            // Monte Carlo simulations per (target, share)
constexpr int MC_RUNS_MIN = 40;         // lower bound when the decision budget forces fewer runs
constexpr double DECISION_BUDGET_MS = 5.0; // target max time of one bot decision
constexpr long MC_WORK_BUDGET = 400000; // simulated tile-steps per decision ~ DECISION_BUDGET_MS (calibrated in core_tests)
constexpr int MC_TILES_PER_REGION = 12; // corridor tiles to take when crossing one region (abstraction)
constexpr double SHARES[3] = {0.30, 0.50, 0.70}; // troop shares the bot evaluates
constexpr int BOT_SITES = 4;            // a bot spreads each building type over this many tiles, then stacks on them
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

// ---- Difficulty: the bots are equally smart on every level and follow the player's rules;
// only the troops they START with differ.
enum class Difficulty { Easy = 0, Normal = 1, Hard = 2 };
constexpr double BOT_BASE_CAP[3] = {17500.0, 20000.0, 30000.0};     // troop cap of a smart bot at the start (the player: PLAYER_BASE_CAP)
constexpr double BOT_GROWTH[3] = {0.55, 0.7, 1.0};                   // smart bots get new troops at this share of the player's speed
constexpr double START_SHARE = 0.4;      // everyone starts with this share of the cap (player 10k, bots 7k / 8k / 12k)
// No dogpiling: a nation that is already attacked by k other nations is worth 1 / (1 + DOGPILE_K * k)
// as a target, so neighbours spread their attacks instead of all jumping on the weakest one.
constexpr double DOGPILE_K = 0.8;
} // namespace cfg
