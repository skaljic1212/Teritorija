#pragma once
// Owns the whole game state and advances it (spec 3, 4). Knows nothing about the GUI:
// the GUI calls tick(), issueAttack(), build() and reads state through const getters.
#include <cstdint>
#include <memory>
#include <vector>
#include <utility>
#include "Attack.h"
#include "Events.h"
#include "Map.h"
#include "GameConfig.h"
#include "Nation.h"
#include "RegionGraph.h"
#include "Rng.h"
#include "ai/BotAgent.h"

class Game
{
public:
    enum class State { Running, Over };

private:
    Rng _rng;                       // the ONE generator of this game
    Map _map;
    RegionGraph _regions;
    std::vector<Nation> _nations;
    std::vector<Attack> _attacks;
    std::vector<int> _frontScratch; // reused buffer for battle::frontier
    std::vector<std::pair<double, int>> _frontScored; // (attacker neighbours + noise, tile)
    GameEvent _lastEvent;
    std::vector<Notice> _notices;   // grows during a game; read by the GUI
    struct PendingBuild { int tile, nation; Building b; long readyTick; };
    std::vector<PendingBuild> _pending;     // ordered buildings, finished after BUILD_DELAY_TICKS
    void stepBuilds();
    void destroyShield(int tile);
    std::vector<int> _shieldTiles;  // every tile with a shield (shields change owner with the tile)
public:
    struct Alliance { int a, b; long until; };
    struct Offer { int from, to; long expires, answerAt; };     // answerAt: when a bot decides
    enum class OfferResult { Sent, Made, AlreadyAllied, Waiting, TooSoon, NotPossible };
private:
    std::vector<Alliance> _alliances;
    std::vector<Offer> _offers;
    std::vector<long> _askAgain;        // per nation: earliest tick for the player's next request to it
    std::vector<long> _botAskAgain;     // per nation: earliest tick for its next request to the player
    void stepDiplomacy();
    void makeAlliance(int a, int b);
    long _tick = 0;
    int _landTiles = 0;
    MapScan _scan;                      // shared by the bots
    int _nextAttackId = 1;
    int _humanId = 0;               // -1 = bots-only game (tests)
    int _lakes = 0;
    State _state = State::Running;
    int _winner = -1;               // nation that reached WIN_LAND_SHARE, -1 if none
    int _numNations = cfg::NUM_NATIONS;    // real nations (player + AI bots): ids 0.._numNations-1
    int _numTribes = cfg::NUM_TRIBES;      // tribes: ids _numNations.._numNations+_numTribes-1
    int _mapW = cfg::MAP_W, _mapH = cfg::MAP_H;
    bool _botsEnabled = true;
    bool _awaitingSpawn = false;
    cfg::Difficulty _difficulty = cfg::Difficulty::Normal;
    bool _bosnia = true;            // map of Bosnia (false: random lakes map, tests / -map=WxH)    // the player still has to choose a start tile (game frozen)
    std::vector<std::unique_ptr<BotAgent>> _bots;   // index = nation id, null for the human
    double _lastTickUs = 0;

    void placeNations();
    void growBlob(int nation, int spawn, int tiles);
    bool circleFree(int tile, int r2) const;        // whole circle on free land?
public:
    // The `tiles` free land tiles nearest to spawn (connected): an uneven circle, cut only by water, borders or other land.
    std::vector<int> startArea(int nation, int spawn, int tiles) const;
private:
    int pickSpawn(const std::vector<int>& spawns, double minDist, int r2);
    void stepTribes();
    void stepEconomy();
    void stepAttacks();
    void advanceAttack(Attack& a);
    void checkEnd();
    void eliminate(int nation);

public:
    // humanId = 0: nation 0 is the player; humanId = -1: all nations are bots.
    explicit Game(std::uint32_t seed = 1, int humanId = 0, int numNations = cfg::NUM_NATIONS,
                  int mapW = cfg::MAP_W, int mapH = cfg::MAP_H, int numTribes = cfg::NUM_TRIBES, bool bosnia = true,
                  cfg::Difficulty difficulty = cfg::Difficulty::Normal);
    cfg::Difficulty difficulty() const { return _difficulty; }
    void reset(std::uint32_t seed);

    void tick();

    // Starts an attack of `attacker` toward focusTile, committing share (0..1] of its home troops.
    // The target is the owner of focusTile (neutral or enemy); attacker must share a border with it.
    // If an attack on the same target is already running, troops are added and the focus moves.
    // Returns the attack id, 0 if all troops were used to destroy the target's attacks on me,
    // or -1 if not allowed.
    // targetOwner: -2 = owner of focusTile; otherwise the nation (-1 neutral) to fight first while
    // the front pushes toward focusTile (used by bots whose route crosses other land first).
    int issueAttack(int attacker, int focusTile, double share, int targetOwner = -2);
    // Cancels all attacks of `attacker`; surviving troops return home. Returns how many were cancelled.
    int cancelAttacks(int attacker);
    void cancelAttack(int attackId);

    // ---- alliances (player <-> smart nations)
    bool allied(int a, int b) const;
    int allies(int nation) const;                           // how many
    long allianceTicksLeft(int a, int b) const;             // 0 = not allied
    OfferResult offerAlliance(int from, int to);            // "letter": the other side decides
    bool answerOffer(int from, int to, bool accept);        // the player's answer to a request
    void breakAlliance(int by, int other);
    const std::vector<Alliance>& alliances() const { return _alliances; }
    const std::vector<Offer>& offers() const { return _offers; }

    bool canBuild(int nation, int tile, Building b) const;
    bool build(int nation, int tile, Building b);
    int buildCost(int nation, Building b) const;
    double growthPerTick(int nation) const; // troops gained per tick (negative above the cap)
    int goldPerTick(int nation) const;      // base income + factories + cities (not land)
    int cityLevels(int nation) const;       // cities without the free capital
    // SHIELD_SPEED_DIV if tile is within SHIELD_RADIUS of a shield of `owner`, else 1
    double shieldFactor(int tile, int owner) const;
    struct PendingView { int tile, nation; Building b; double progress; };
    std::vector<PendingView> pendingBuilds() const;       // buildings under construction (for the GUI)
    bool underConstruction(int tile) const;
    // 0..1: share of the full capture speed for an attack (troop ratio, shields)
    double captureSpeed(const Attack& a, int tile) const;

    // ---- read-only access (GUI, AI, tests)
    const Map& map() const { return _map; }
    const RegionGraph& regions() const { return _regions; }
    const MapScan& scan() const { return _scan; }          // rebuilt every tick before the bots think
    const std::vector<Nation>& nations() const { return _nations; }
    const Nation& nation(int i) const { return _nations[i]; }
    const std::vector<Attack>& attacks() const { return _attacks; }
    const GameEvent& lastEvent() const { return _lastEvent; }
    const std::vector<Notice>& notices() const { return _notices; }
    long tickCount() const { return _tick; }
    std::uint32_t seed() const { return _rng.seed(); }
    State state() const { return _state; }
    int winner() const { return _winner; }
    int humanId() const { return _humanId; }
    int numNations() const { return _numNations; }     // without tribes
    int numTribes() const { return _numTribes; }
    bool isTribe(int n) const { return n >= _numNations; }
    void setBotsEnabled(bool on) { _botsEnabled = on; }
    // Player picks the start position: removes the automatic start of the human nation and
    // freezes the game until placeHuman() succeeds.
    void deferHumanSpawn();
    bool canPlaceHuman(int tile) const;
    bool placeHuman(int tile);
    bool awaitingSpawn() const { return _awaitingSpawn; }
    // Lets an (aggressive) bot play the human nation: demo mode and end-screen testing.
    void enableAutopilot()
    {
        if (_humanId >= 0 && !_bots[_humanId])
            _bots[_humanId] = std::make_unique<BotAgent>(_humanId, Personality::make(PersonalityType::Aggressive));
    }
    const BotAgent* bot(int nation) const { return nation >= 0 && nation < (int)_bots.size() ? _bots[nation].get() : nullptr; }
    double lastTickMicros() const { return _lastTickUs; }
    bool playerWon() const { return _state == State::Over && _humanId >= 0 && _winner == _humanId; }
    int landTiles() const { return _landTiles; }
    int lakes() const { return _lakes; }
    double landShare(int nation) const;
    double baseCap(int nation) const;       // troop cap of the player / a smart bot without cities and extra land
    double troopCap(int nation) const;
    double troopsInAttacks(int nation) const;
    // FNV-1a hash of owners, buildings, troops, gold -> used by the determinism test
    std::uint64_t stateHash() const;

    // ---- mutators used by events (and the attack logic)
    Rng& rng() { return _rng; }
    Nation& nationMut(int i) { return _nations[i]; }
    // Changes the owner of a tile and keeps all nation counters consistent.
    // Buildings stay on the tile and change hands with it.
    void setOwner(int tile, int newOwner);
};
