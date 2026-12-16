#pragma once
// EN03 – Utility-based agent with the cycle  perceive -> decide -> act.
// EN04 – Goal priority as a small state machine + goal tree:
//          Defend  >  Attack / Expand  >  Build  >  Wait
//        (the first goal that produces an action wins).
// EN05/EN06 – BFS and A* (ai/Search.h) for routes, reinforcement and build placement.
// Monte Carlo (ai/MonteCarlo.h) gives P(success) and E[losses] for the expected utility,
// and a softmax over the positive-utility actions adds controlled randomness (spec 5.5).
#include <string>
#include <vector>
#include "Personality.h"
#include "Search.h"
#include "../Rng.h"

class Game;
struct Attack;

enum class Goal { Wait = 0, Defend, Attack, Expand, Build };
const char* goalName(Goal g);

// Everything the debug overlay / panel shows about a bot's last decision.
struct BotDebug
{
    long tick = -1;
    Goal goal = Goal::Wait;
    std::vector<std::string> goalPath;  // WIN -> take city X -> break R1 -> R2 -> gather at R0
    std::vector<int> route;             // A* route (region ids) of the chosen target
    int targetRegion = -1;
    int targetTile = -1;
    double pSuccess = 0;
    double eu = 0;
    double share = 0;
    int candidates = 0;
    search::Stats aStar;                // stats of the chosen target's searches
    search::Stats bfs;
    double aStarCost = 0, bfsCost = 0;
    int aStarLen = 0, bfsLen = 0;
    double decisionMs = 0;
    int mcRuns = 0;
    long mcWork = 0;                    // simulated tile-steps (runs x route length)
    std::vector<int> dangerTiles;       // own border tiles with P(lose) > threshold
    std::vector<double> regionCost;     // A* entry cost per region (for the F2 overlay)
};

// Who owns what in every region. Built once per tick and shared by all bots that think in it
// (land changes hands only after the bots have decided).
struct MapScan
{
    int owners = 0;                     // number of nation ids
    std::vector<int> count;             // [region * (owners + 1) + owner + 1]: land tiles, owner -1 = neutral
    std::vector<std::vector<int>> buildings;    // building tiles per region
    void build(const Game& g);
};

// Snapshot of the game from one bot's point of view (spec 5.1). Perfect information.
struct BotView
{
    struct RegionInfo
    {
        int neutral = 0;
        const int* tiles = nullptr;     // land tiles per nation id (shared MapScan; includes mine)
        const std::vector<int>* buildings = nullptr;    // all building tiles (shared MapScan)
        bool startRegion = false;       // contains one of my border tiles
    };
    int me = -1;
    double troops = 0, cap = 0, myD = 0;
    int gold = 0;
    std::vector<double> nationD;        // troops per tile, per nation
    std::vector<double> nationCapD;     // troop cap per tile, per nation
    std::vector<double> nationGrowth;   // troops per tile per tick (0 at cap), per nation
    std::vector<RegionInfo> regions;
    std::vector<int> borderTiles;       // my tiles that touch non-own land
    std::vector<int> frontTiles;        // foreign / neutral land tiles that touch my land
    std::vector<int> frontWith;         // [owner + 1]: tiles of that owner (or neutral) touching me = front length
    std::vector<int> startRegions;      // regions that contain my border tiles
    std::vector<double> enterCost;      // A* edge cost into each region
    std::vector<const Attack*> incoming;
    std::vector<const Attack*> outgoing;
};

class BotAgent
{
    int _id;
    Personality _p;
    int _mcRuns;                        // adapted to stay inside DECISION_BUDGET_MS
    long _work = 0;                     // simulated battle steps in the current decision
    long _nextThink = 0;                // human-like: decides about once a second, not every tick
    long _buyAt = -1;                   // has the gold, orders the building at this tick (-1 = not enough gold)
    long _shieldAt = -1;                // same for a shield
    bool hesitate(Game& g, long& at, double mul) const;
    long _defensiveUntil = -1;          // while > tick, attack shares are capped
    BotDebug _dbg;

    struct Candidate
    {
        int region = -1;
        int tile = -1;                  // focus tile of the attack
        double bonus = 0;               // building value
        std::string label;              // for the goal tree
        bool enemy = false;
        bool expand = false;            // neutral expansion target
        search::PathResult route, bfs;
        double eu = -1e300, p = 0, loss = 0, share = 0;
    };

    void perceive(const Game& g, BotView& v) const;
    bool decideDefend(Game& g, const BotView& v);
    bool decideAttack(Game& g, const BotView& v);
    bool decideBuild(Game& g, const BotView& v);
    bool decideShield(Game& g, const BotView& v);
    void collectCandidates(const Game& g, const BotView& v, std::vector<Candidate>& out) const;
    void evaluate(const Game& g, const BotView& v, Candidate& c, Rng& mcRng);
    int legTargetOwner(const Game& g, const BotView& v, int focusTile) const;
    double targetMul(const Game& g, int owner) const;   // difficulty + no dogpiling

public:
    BotAgent(int id, const Personality& p);
    // Utility of an alliance with `other` for this bot: strong partner and danger from others raise it,
    // a leader, a nation with many allies or one that breaks its word lower it.
    double allianceScore(const Game& g, int other) const;
    void think(Game& g);                // perceive -> decide -> act (one action at most)
    const BotDebug& debug() const { return _dbg; }
    const Personality& personality() const { return _p; }
    int id() const { return _id; }
    bool wakesUp(long tick) const { return tick >= _nextThink; }
    void sleepUntil(long tick) { _nextThink = tick; }
};
