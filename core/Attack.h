#pragma once
// Attacks as advancing fronts + stochastic battle resolution (spec 3.4, 3.5.1).
#include <vector>

class Map;
class Rng;

// An active attack: troops taken from the attacker's home troops travel to the front
// (delayTicks) and then push along the WHOLE border shared with the target: every tick a random
// share (FRONT_ADVANCE_P, at least FRONT_MIN_TILES) of all frontier tiles is fought over.
struct Attack
{
    int id = -1;
    int attacker = -1;
    int target = -1;            // target owner, -1 = neutral land
    int focusTile = -1;         // clicked tile / AI target (shown in the GUI; the front is the whole border)
    double troops = 0;          // committed troops still alive
    double committed = 0;       // troops at launch (for statistics / debug)
    int delayTicks = 0;         // travel time left before the front starts fighting
    int tilesTaken = 0;
    int lastFrontWidth = 0;
    int lastTile = -1;          // last tile taken (GUI effects)
    int goldGained = 0;         // gold earned by this attack (tribe tiles)
    bool active = true;
};

struct BattleResult
{
    bool taken = false;
    double attackerLoss = 0;
    double defenderLoss = 0;
};

namespace battle
{
// P(attacker takes tile) = A / (A + DEF_FACTOR * D * defMod)
//  A      = committed troops / current front width
//  D      = defender troops per owned tile
//  defMod = CITY_DEF_BONUS on city tiles, else 1
double winProbability(double A, double D, double defMod = 1.0);

// One battle for one tile; all randomness from rng (the game's or the AI's own copy).
BattleResult resolve(Rng& rng, double A, double D, double defMod = 1.0);

// All frontier tiles of `target` (or neutral land when target == -1) that touch the attacker,
// i.e. the whole shared border. Written into out in tile order.
void frontier(const Map& map, int attacker, int target, std::vector<int>& out);

// Number of tiles fought over this tick for a frontier of n tiles.
int tilesPerTick(int n, double mul = 1.0);   // mul: ENEMY_ADVANCE_MUL against an owner
} // namespace battle
