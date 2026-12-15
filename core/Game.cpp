#include "Game.h"
#include "GameConfig.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace
{
// AI nations are named after Bosnian cities
const char* kCities[] = {"Banja Luka", "Tuzla", "Zenica", "Mostar", "Bihać", "Bijeljina", "Brčko", "Prijedor", "Doboj",
                         "Trebinje", "Cazin", "Travnik", "Goražde", "Livno", "Konjic", "Visoko", "Jajce", "Foča",
                         "Zvornik", "Gradačac", "Sanski Most", "Bugojno", "Gračanica", "Široki Brijeg", "Derventa",
                         "Velika Kladuša", "Kakanj", "Lukavac", "Živinice", "Srebrenik", "Tešanj", "Maglaj"};
// tribes on random maps are named after rivers and mountains (on the Bosnia map: after the municipality they start in)
const char* kTribeNames[] = {"Drina", "Una", "Sana", "Vrbas", "Neretva", "Bosna", "Lašva", "Krivaja", "Spreča", "Rama",
                             "Ukrina", "Fojnica", "Prača", "Unac", "Sutjeska", "Željeznica", "Miljacka", "Trebišnjica",
                             "Buna", "Pliva", "Janj", "Drinjača", "Usora", "Tinja", "Bjelašnica", "Igman", "Jahorina",
                             "Treskavica", "Vlašić", "Kozara", "Romanija", "Zelengora", "Maglić", "Prenj", "Čvrsnica",
                             "Vranica", "Grmeč", "Majevica", "Ozren", "Konjuh", "Velež", "Cincar", "Raduša", "Lelija",
                             "Bitovnja", "Visočica", "Zvijezda", "Javor", "Motajica", "Plješevica", "Šator", "Klekovača",
                             "Osječenica", "Dinara", "Kamešnica", "Vran", "Čabulja", "Čvrstica", "Borašnica", "Ljubuša",
                             "Tušnica", "Golija", "Lebršnik", "Volujak"};
}

Game::Game(std::uint32_t seed, int humanId, int numNations, int mapW, int mapH, int numTribes, bool bosnia,
           cfg::Difficulty difficulty)
: _rng(seed)
, _difficulty(difficulty)
, _humanId(humanId)
, _numNations(std::clamp(numNations, 2, 32))
, _numTribes(std::clamp(numTribes, 0, 64))
, _bosnia(bosnia)
, _mapW(mapW)
, _mapH(mapH)
{
    reset(seed);
}

void Game::reset(std::uint32_t seed)
{
    _rng.reseed(seed);
    _map = Map(_mapW, _mapH);
    _lakes = _bosnia ? _map.generateBosnia() : _map.generate(_rng);
    _regions.build(_map);
    _landTiles = _map.landCount();
    _attacks.clear();
    _lastEvent = GameEvent();
    _notices.clear();
    _shieldTiles.clear();
    _pending.clear();
    _tick = 0;
    _nextAttackId = 1;
    _state = State::Running;
    _winner = -1;

    _nations.assign(_numNations + _numTribes, Nation());
    _bots.clear();
    _bots.resize(_numNations + _numTribes);
    int botIndex = 0;
    for (int i = 0; i < _numNations; ++i)
    {
        Nation& n = _nations[i];
        n.id = i;
        if (i == _humanId) n.name = "You";
        else n.name = kCities[(_humanId >= 0 && i > _humanId) ? i - 1 : i];
        n.isHuman = (i == _humanId);
        n.troops = cfg::START_TROOPS;
        n.gold = cfg::START_GOLD;
        if (!n.isHuman)
        {
            // Personalities in turn: aggressive, economic, cautious, ...
            // In bots-only games the rotation also shifts with the seed so that over many
            // seeds every personality plays from every slot (fair statistics in test 6).
            int k = (botIndex + (_humanId < 0 ? (int)(seed % 3) : 0)) % 3;
            Personality p = Personality::make((PersonalityType)k);
            const cfg::DifficultyParams& d = cfg::DIFFICULTY[(int)_difficulty];
            p.attackReady = std::clamp(p.attackReady + d.attackReadyAdd, 0.2, 0.9);
            p.temperature *= d.temperatureMul;
            p.riskPenalty *= d.riskMul;
            p.mcRunsMul = d.mcRunsMul;
            _bots[i] = std::make_unique<BotAgent>(i, p);
            ++botIndex;
        }
    }
    for (int i = _numNations; i < _numNations + _numTribes; ++i)
    {
        Nation& n = _nations[i];
        n.id = i;
        n.name = kTribeNames[i - _numNations];       // replaced by the municipality on the Bosnia map
        n.isTribe = true;
        n.troops = cfg::TRIBE_START_TROOPS;
        n.gold = 0;
    }
    placeNations();
}

// ------------------------------------------------------------------ setup

int Game::pickSpawn(const std::vector<int>& spawns, double minDist)
{
    for (;;)
    {
        for (int attempt = 0; attempt < 2000; ++attempt)
        {
            int t = _rng.uniformInt(0, _map.size() - 1);
            if (!_map.isLand(t) || _map.owner(t) >= 0) continue;
            bool farEnough = true;
            for (int s : spawns)
            {
                double dx = _map.xOf(t) - _map.xOf(s), dy = _map.yOf(t) - _map.yOf(s);
                if (std::sqrt(dx * dx + dy * dy) < minDist) { farEnough = false; break; }
            }
            if (farEnough) return t;
        }
        minDist *= 0.9;     // map too crowded: relax rather than hang
    }
}

void Game::placeNations()
{
    // real nations first (far apart), then the tribes in the gaps between them
    std::vector<int> spawns;
    std::vector<std::string> taken;     // names in use (tribe names must not repeat bot or tribe names)
    bool botsNamed = false;
    for (Nation& n : _nations)
    {
        if (n.isTribe && !botsNamed)    // all real nations are placed: name each AI after its nearest city
        {
            botsNamed = true;
            if (_bosnia)
            {
                std::vector<int> tiles, ids;
                for (const Nation& b : _nations)
                    if (!b.isTribe && !b.isHuman) { tiles.push_back(b.spawnTile); ids.push_back(b.id); }
                std::vector<std::string> names = _map.bosniaCityNames(tiles);
                for (size_t i = 0; i < ids.size(); ++i) _nations[ids[i]].name = names[i];
            }
            for (const Nation& b : _nations)
                if (!b.isTribe) taken.push_back(b.name);
        }
        int spawn = pickSpawn(spawns, n.isTribe ? cfg::TRIBE_SPAWN_MIN_DIST : cfg::SPAWN_MIN_DIST);
        spawns.push_back(spawn);
        if (n.isTribe && _bosnia)       // tribe = the municipality it starts in
        {
            n.name = _map.bosniaMunicipality(spawn, taken);
            taken.push_back(n.name);
        }
        n.spawnTile = spawn;
        growBlob(n.id, spawn, n.isTribe ? cfg::TRIBE_START_TILES : cfg::START_TILES);
        if (n.isTribe) continue;                       // tribes have no capital
        _map.tile(spawn).building = Building::City;   // the capital
        _map.tile(spawn).level = 1;
        n.cities++;
        n.capitalTile = spawn;
    }
}

// Randomised BFS: repeatedly take a random tile from the frontier instead of the oldest one,
// which gives an irregular, blob-like start territory.
void Game::growBlob(int nation, int spawn, int tiles)
{
    std::vector<int> frontier{spawn};
    int claimed = 0;
    while (claimed < tiles && !frontier.empty())
    {
        int k = _rng.uniformInt(0, (int)frontier.size() - 1);
        int t = frontier[k];
        frontier[k] = frontier.back();
        frontier.pop_back();
        if (!_map.isLand(t) || _map.owner(t) >= 0) continue;
        setOwner(t, nation);
        ++claimed;
        int nb[4];
        int c = _map.neighbors(t, nb);
        for (int j = 0; j < c; ++j)
            if (_map.isLand(nb[j]) && _map.owner(nb[j]) < 0)
                frontier.push_back(nb[j]);
    }
}

// ------------------------------------------------------------------ ownership

void Game::setOwner(int tile, int newOwner)
{
    Tile& t = _map.tile(tile);
    int old = t.owner;
    if (old == newOwner) return;
    if (old >= 0)
    {
        Nation& o = _nations[old];
        o.tiles--;
        if (t.building == Building::City) o.cities -= t.level;          // a stack counts as t.level buildings
        if (t.building == Building::Factory) o.factories -= t.level;
        if (t.building == Building::Shield) o.shields--;
        if (o.capitalTile == tile) o.capitalTile = -1;   // capital lost (the city itself stays)
    }
    t.owner = (std::int8_t)newOwner;
    if (newOwner >= 0)
    {
        Nation& n = _nations[newOwner];
        n.tiles++;
        if (t.building == Building::City) n.cities += t.level;
        if (t.building == Building::Factory) n.factories += t.level;
        if (t.building == Building::Shield) n.shields++;
    }
}

// ------------------------------------------------------------------ tick

void Game::tick()
{
    if (_state != State::Running || _awaitingSpawn) return;
    auto t0 = std::chrono::steady_clock::now();
    ++_tick;
    stepEconomy();
    stepBuilds();
    if (_botsEnabled)   // staggered: at most one bot (per 5 nations) thinks in a tick
        for (auto& b : _bots)
        {
            if (!b) continue;
            // the autopilot of the player's nation always thinks at the normal rate
            const int every = b->id() == _humanId ? cfg::BOT_THINK_INTERVAL : cfg::DIFFICULTY[(int)_difficulty].thinkInterval;
            if (_nations[b->id()].alive && _tick % every == b->id() % every)
                b->think(*this);
        }
    stepTribes();
    stepAttacks();
    GameEvent ev = events::maybeTrigger(*this);
    if (ev.type != EventType::None) _lastEvent = ev;
    for (Nation& n : _nations)
        if (n.alive && n.tiles == 0) eliminate(n.id);
    checkEnd();
    _lastTickUs = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
}

// Tribes follow one fixed rule, the same every time (no search, no randomness):
// every TRIBE_THINK_INTERVAL ticks, if troops >= TRIBE_EXPAND_READY of the cap and the tribe is
// smaller than TRIBE_MAX_TILES, send TRIBE_EXPAND_SHARE of its troops into neutral land.
void Game::stepTribes()
{
    for (int id = _numNations; id < _numNations + _numTribes; ++id)
    {
        const Nation& n = _nations[id];
        if (!n.alive || (_tick + id) % cfg::TRIBE_THINK_INTERVAL != 0) continue;
        if (n.tiles >= cfg::TRIBE_MAX_TILES || n.troops < cfg::DIFFICULTY[(int)_difficulty].tribeReady * troopCap(id)) continue;
        battle::frontier(_map, id, -1, _frontScratch);
        if (_frontScratch.empty()) continue;
        int focus = _frontScratch.front();
        issueAttack(id, focus, cfg::DIFFICULTY[(int)_difficulty].tribeShare, -1);
    }
}

void Game::stepEconomy()
{
    for (Nation& n : _nations)
    {
        if (!n.alive) continue;
        double cap = troopCap(n.id);
        if (n.troops < cap)
        {
            double growth = cfg::BASE_GROWTH + cfg::TILE_GROWTH * n.tiles + cfg::CITY_GROWTH * n.cities;
            if (!n.isHuman && !n.isTribe) growth *= cfg::DIFFICULTY[(int)_difficulty].growthMul;   // difficulty
            n.troops = std::min(cap, n.troops + growth);
        }
        n.goldFrac += double(cfg::GOLD_PER_TILE * n.tiles) / cfg::GOLD_TILE_DIVISOR + cfg::FACTORY_GOLD * n.factories;
        int whole = (int)n.goldFrac;
        n.gold += whole;
        n.goldFrac -= whole;
    }
}

void Game::stepAttacks()
{
    // Counter-attacks clash (rule added during balancing): if X attacks Y while Y attacks X,
    // the two armies meet first and destroy each other 1:1. Without it both fronts kept retaking
    // the same strip of border forever while feeding ever more troops into it.
    for (size_t i = 0; i < _attacks.size(); ++i)
        for (size_t j = i + 1; j < _attacks.size(); ++j)
        {
            Attack& a = _attacks[i];
            Attack& b = _attacks[j];
            if (!a.active || !b.active || a.target != b.attacker || b.target != a.attacker) continue;
            if (a.delayTicks > 0 || b.delayTicks > 0) continue;
            double m = std::min(a.troops, b.troops);
            a.troops -= m;
            b.troops -= m;
            if (a.troops < 1.0) a.active = false;
            if (b.troops < 1.0) b.active = false;
        }

    for (Attack& a : _attacks)
        if (a.active) advanceAttack(a);

    // Finished attacks: surviving troops go home
    for (Attack& a : _attacks)
        if (!a.active && a.troops > 0 && _nations[a.attacker].alive)
        {
            _nations[a.attacker].troops += a.troops;
            a.troops = 0;
        }
    _attacks.erase(std::remove_if(_attacks.begin(), _attacks.end(), [](const Attack& a) { return !a.active; }),
                   _attacks.end());
}

void Game::advanceAttack(Attack& a)
{
    if (!_nations[a.attacker].alive || (a.target >= 0 && !_nations[a.target].alive))
    {
        a.active = false;
        return;
    }
    if (a.delayTicks > 0)       // troops still marching to the front
    {
        --a.delayTicks;
        return;
    }
    // attrition while fighting: the army melts steadily (10k -> 9k -> 8k ...)
    a.troops -= cfg::ATTACK_ATTRITION * a.committed;
    if (a.troops < 1.0)
    {
        a.troops = 0;
        a.active = false;
        return;
    }
    // The front is the whole border shared with the target.
    battle::frontier(_map, a.attacker, a.target, _frontScratch);
    a.lastFrontWidth = (int)_frontScratch.size();
    if (_frontScratch.empty())
    {
        a.active = false;       // nothing left to conquer on this front
        return;
    }

    // Local attacking strength: committed troops spread over the WHOLE front
    double A = a.troops / _frontScratch.size();
    // This tick k tiles of the border are fought over. Tiles with more attacker neighbours go first
    // (random tie-break from the game's Rng), so dents fill in and the whole surface grows as a
    // smooth blob instead of ragged spikes.
    int k = battle::tilesPerTick((int)_frontScratch.size(), a.target >= 0 ? cfg::ENEMY_ADVANCE_MUL : 1.0);
    _frontScored.clear();
    for (int tile : _frontScratch)
    {
        int nb[4], cnt = _map.neighbors(tile, nb), own = 0;
        for (int j = 0; j < cnt; ++j) own += _map.owner(nb[j]) == a.attacker;
        _frontScored.push_back({own + _rng.uniform(0.0, cfg::FRONT_NOISE), tile});
    }
    std::partial_sort(_frontScored.begin(), _frontScored.begin() + k, _frontScored.end(),
                      [](const auto& x, const auto& y) { return x.first > y.first; });
    _frontScratch.resize(k);
    for (int j = 0; j < k; ++j) _frontScratch[j] = _frontScored[j].second;
    for (int tile : _frontScratch)
    {
        // capture speed: weak attacks (or shielded tiles) skip some front tiles this tick
        if (_rng.uniform() >= captureSpeed(a, tile)) continue;
        if (a.target < 0)
        {
            if (a.troops < cfg::NEUTRAL_COST) break;
            setOwner(tile, a.attacker);
            a.troops -= cfg::NEUTRAL_COST;
            a.tilesTaken++;
            a.lastTile = tile;
            continue;
        }
        if (a.troops <= 0) break;
        Nation& def = _nations[a.target];
        double D = def.tiles > 0 ? def.troops / def.tiles : 0.0;
        double mod = _map.tile(tile).building == Building::City ? cfg::CITY_DEF_BONUS : 1.0;
        BattleResult r = battle::resolve(_rng, A, D, mod);
        a.troops -= r.attackerLoss;
        def.troops = std::max(0.0, def.troops - r.defenderLoss);
        if (r.taken)
        {
            if (tile == def.capitalTile)
            {
                int loot = (int)(def.gold * cfg::CAPITAL_GOLD_LOOT);
                def.gold -= loot;
                _nations[a.attacker].gold += loot;
                _notices.push_back({Notice::Type::CapitalCaptured, a.attacker, a.target, loot, tile, _tick});
            }
            if (_map.tile(tile).building == Building::Shield) destroyShield(tile);   // shields do not change owner
            setOwner(tile, a.attacker);
            a.tilesTaken++;
            a.lastTile = tile;
            if (def.isTribe)        // every conquered tribe tile pays
            {
                _nations[a.attacker].gold += cfg::TRIBE_TILE_GOLD;
                a.goldGained += cfg::TRIBE_TILE_GOLD;
            }
            if (def.tiles == 0)     // last tile taken: the winner takes ALL its gold
            {
                int loot = def.gold;
                def.gold = 0;
                _nations[a.attacker].gold += loot;
                _notices.push_back({def.isTribe ? Notice::Type::TribeDestroyed : Notice::Type::NationEliminated,
                                    a.attacker, a.target, loot, tile, _tick});
            }
        }
    }
    if (a.troops < 1.0 || (a.target < 0 && a.troops < cfg::NEUTRAL_COST))
        a.active = false;
    if (a.troops < 0) a.troops = 0;
}

void Game::eliminate(int nation)
{
    Nation& n = _nations[nation];
    n.alive = false;
    n.troops = 0;
    n.capitalTile = -1;
    for (Attack& a : _attacks)
        if (a.attacker == nation)
        {
            a.active = false;
            a.troops = 0;
        }
}

void Game::checkEnd()
{
    // last real nation standing wins (tribes do not count)
    int alive = 0, last = -1;
    for (const Nation& n : _nations)
        if (n.alive && !n.isTribe) { ++alive; last = n.id; }
    if (alive == 1)
    {
        _state = State::Over;
        _winner = last;
        return;
    }
    for (const Nation& n : _nations)
        if (n.alive && !n.isTribe && n.tiles >= cfg::WIN_LAND_SHARE * _landTiles)
        {
            _state = State::Over;
            _winner = n.id;
            return;
        }
    if (_humanId >= 0 && !_nations[_humanId].alive)
    {
        _state = State::Over;
        _winner = -1;
        return;
    }
}

// ------------------------------------------------------------------ commands

int Game::issueAttack(int attacker, int focusTile, double share, int targetOwner)
{
    if (_state != State::Running) return -1;
    if (attacker < 0 || attacker >= (int)_nations.size() || !_nations[attacker].alive) return -1;
    if (focusTile < 0 || focusTile >= _map.size() || !_map.isLand(focusTile)) return -1;
    int target = (targetOwner == -2) ? _map.owner(focusTile) : targetOwner;
    if (target == attacker || target < -1 || target >= (int)_nations.size()) return -1;
    if (target >= 0 && !_nations[target].alive) return -1;
    if (_nations[attacker].isTribe && target >= 0) return -1;   // tribes never attack anyone
    // peace period: neutral land and tribes only
    if (target >= 0 && !_nations[target].isTribe && _tick < cfg::PEACE_TICKS) return -1;

    // attacker must share a border with the target
    battle::frontier(_map, attacker, target, _frontScratch);
    if (_frontScratch.empty()) return -1;

    share = std::clamp(share, 0.0, 1.0);
    Nation& n = _nations[attacker];
    double troops = n.troops * share;
    if (troops < 1.0) return -1;
    n.troops -= troops;

    // Counter-attack: troops sent against a nation that is attacking me first destroy its
    // incoming armies 1:1 (10k incoming, 20k sent -> the incoming attack is gone, 10k go on).
    for (Attack& b : _attacks)
    {
        if (!b.active || b.attacker != target || b.target != attacker || troops < 1.0) continue;
        double m = std::min(b.troops, troops);
        b.troops -= m;
        troops -= m;
        if (b.troops < 1.0) { b.troops = 0; b.active = false; }
        _notices.push_back({Notice::Type::AttackRepelled, attacker, target, (int)m, b.focusTile, _tick});
    }
    if (troops < 1.0) return 0;     // everything was used up repelling the incoming attack(s)

    for (Attack& a : _attacks)
        if (a.active && a.attacker == attacker && a.target == target)
        {
            a.troops += troops;     // reinforce the running front and re-aim it
            a.committed += troops;
            a.focusTile = focusTile;
            return a.id;
        }

    // Travel time: distance from the closest own tile to the focus tile / TROOP_SPEED
    int fx = _map.xOf(focusTile), fy = _map.yOf(focusTile);
    double best = 1e18;
    for (int i = 0; i < _map.size(); ++i)
        if (_map.owner(i) == attacker)
        {
            double dx = _map.xOf(i) - fx, dy = _map.yOf(i) - fy;
            best = std::min(best, dx * dx + dy * dy);
        }
    double dist = std::sqrt(best);

    Attack a;
    a.id = _nextAttackId++;
    a.attacker = attacker;
    a.target = target;
    a.focusTile = focusTile;
    a.troops = a.committed = troops;
    a.delayTicks = std::max(0, (int)((dist - 1.0) / cfg::TROOP_SPEED)); // adjacent tile = no delay
    _attacks.push_back(a);
    if (target >= 0 && !_nations[target].isTribe)
        _notices.push_back({Notice::Type::AttackLaunched, attacker, target, (int)troops, focusTile, _tick});
    return a.id;
}

int Game::cancelAttacks(int attacker)
{
    int c = 0;
    for (Attack& a : _attacks)
        if (a.active && a.attacker == attacker)
        {
            _nations[attacker].troops += a.troops;
            a.troops = 0;
            a.active = false;
            ++c;
        }
    _attacks.erase(std::remove_if(_attacks.begin(), _attacks.end(), [](const Attack& a) { return !a.active; }),
                   _attacks.end());
    return c;
}

void Game::cancelAttack(int attackId)
{
    for (Attack& a : _attacks)
        if (a.id == attackId && a.active)
        {
            _nations[a.attacker].troops += a.troops;
            a.troops = 0;
            a.active = false;
        }
    _attacks.erase(std::remove_if(_attacks.begin(), _attacks.end(), [](const Attack& a) { return !a.active; }),
                   _attacks.end());
}

void Game::deferHumanSpawn()
{
    if (_humanId < 0 || _awaitingSpawn) return;
    Nation& n = _nations[_humanId];
    for (int i = 0; i < _map.size(); ++i)
        if (_map.owner(i) == _humanId)
        {
            setOwner(i, -1);
            if (_map.tile(i).building == Building::City) { _map.tile(i).building = Building::None; _map.tile(i).level = 0; }
        }
    n.capitalTile = n.spawnTile = -1;
    n.cities = 0;
    _awaitingSpawn = true;
}

bool Game::canPlaceHuman(int tile) const
{
    if (!_awaitingSpawn || tile < 0 || tile >= _map.size() || !_map.isLand(tile) || _map.owner(tile) >= 0) return false;
    const int R = cfg::SPAWN_PICK_MIN_DIST, x0 = _map.xOf(tile), y0 = _map.yOf(tile);
    for (int y = y0 - R; y <= y0 + R; ++y)
        for (int x = x0 - R; x <= x0 + R; ++x)
            if (_map.inBounds(x, y) && _map.owner(_map.idx(x, y)) >= 0) return false;
    return true;
}

bool Game::placeHuman(int tile)
{
    if (!canPlaceHuman(tile)) return false;
    Nation& n = _nations[_humanId];
    n.spawnTile = tile;
    growBlob(_humanId, tile, cfg::START_TILES);
    _map.tile(tile).building = Building::City;
    _map.tile(tile).level = 1;
    n.cities++;
    n.capitalTile = tile;
    _awaitingSpawn = false;
    return true;
}

double Game::shieldFactor(int tile, int owner) const
{
    if (owner < 0) return 1.0;
    const int x = _map.xOf(tile), y = _map.yOf(tile), R2 = cfg::SHIELD_RADIUS * cfg::SHIELD_RADIUS;
    for (int s : _shieldTiles)
    {
        if (_map.owner(s) != owner || _map.tile(s).building != Building::Shield) continue;
        int dx = _map.xOf(s) - x, dy = _map.yOf(s) - y;
        if (dx * dx + dy * dy <= R2) return cfg::SHIELD_SPEED_DIV;
    }
    return 1.0;
}

double Game::captureSpeed(const Attack& a, int tile) const
{
    if (a.target < 0) return cfg::NEUTRAL_SPEED;
    double ratio = a.troops / std::max(1.0, _nations[a.target].troops);
    return std::clamp(ratio / (cfg::RATIO_FULL_SPEED * shieldFactor(tile, a.target)), cfg::SPEED_MIN, 1.0);
}

bool Game::canBuild(int nation, int tile, Building b) const
{
    if (_state != State::Running || b == Building::None) return false;
    if (nation < 0 || nation >= (int)_nations.size() || !_nations[nation].alive) return false;
    if (tile < 0 || tile >= _map.size() || !_map.isLand(tile)) return false;
    if (_map.owner(tile) != nation || underConstruction(tile)) return false;
    // empty tile, or another city on a city / factory on a factory (stacking; shields do not stack)
    const Tile& t = _map.tile(tile);
    if (t.building != Building::None && !(t.building == b && b != Building::Shield && t.level < cfg::MAX_STACK)) return false;
    if (b != Building::Shield && _map.isBorder(tile)) return false;   // shields may stand on the border
    return _nations[nation].gold >= buildCost(nation, b);
}

// Paid at once; the building appears BUILD_DELAY_TICKS later (if the tile is still ours).
bool Game::build(int nation, int tile, Building b)
{
    if (!canBuild(nation, tile, b)) return false;
    _nations[nation].gold -= buildCost(nation, b);
    _pending.push_back({tile, nation, b, _tick + cfg::BUILD_DELAY_TICKS});
    return true;
}

void Game::stepBuilds()
{
    for (size_t i = 0; i < _pending.size();)
    {
        PendingBuild& p = _pending[i];
        if (_tick < p.readyTick) { ++i; continue; }
        Tile& t = _map.tile(p.tile);
        bool stack = t.building == p.b && p.b != Building::Shield && t.level < cfg::MAX_STACK;
        if (t.owner == p.nation && (t.building == Building::None || stack) && _nations[p.nation].alive)   // lost tile: lost building
        {
            Nation& n = _nations[p.nation];
            t.building = p.b;
            t.level = stack ? t.level + 1 : 1;
            if (p.b == Building::City) n.cities++;
            else if (p.b == Building::Factory) n.factories++;
            else
            {
                n.shields++;
                _shieldTiles.push_back(p.tile);
            }
        }
        _pending[i] = _pending.back();
        _pending.pop_back();
    }
}

// a captured shield is destroyed: the attacker cannot keep it
void Game::destroyShield(int tile)
{
    Tile& t = _map.tile(tile);
    if (t.building != Building::Shield) return;
    if (t.owner >= 0) _nations[t.owner].shields--;
    t.building = Building::None;
    t.level = 0;
    _shieldTiles.erase(std::remove(_shieldTiles.begin(), _shieldTiles.end(), tile), _shieldTiles.end());
}

bool Game::underConstruction(int tile) const
{
    for (const PendingBuild& p : _pending)
        if (p.tile == tile) return true;
    return false;
}

std::vector<Game::PendingView> Game::pendingBuilds() const
{
    std::vector<PendingView> v;
    for (const PendingBuild& p : _pending)
        v.push_back({p.tile, p.nation, p.b,
                     1.0 - double(p.readyTick - _tick) / cfg::BUILD_DELAY_TICKS});
    return v;
}

// ------------------------------------------------------------------ queries

int Game::buildCost(int nation, Building b) const
{
    const Nation& n = _nations[nation];
    int owned = b == Building::City ? n.cities : b == Building::Factory ? n.factories : n.shields;
    for (const PendingBuild& p : _pending)      // buildings under construction count too
        owned += p.nation == nation && p.b == b;
    if (b == Building::Shield)                  // own ladder: 400, 600, 800, 1000 (max)
        return std::min(cfg::SHIELD_COST_MAX, cfg::SHIELD_COST + cfg::SHIELD_COST_STEP * owned);
    int base = b == Building::City ? cfg::CITY_COST : cfg::FACTORY_COST;
    return std::min(cfg::BUILD_COST_MAX, (int)(base * (1.0 + cfg::BUILD_COST_GROWTH * owned)));
}

double Game::landShare(int nation) const
{
    return _landTiles ? double(_nations[nation].tiles) / _landTiles : 0.0;
}

double Game::troopCap(int nation) const
{
    return cfg::MAX_TROOPS_PER_TILE * _nations[nation].tiles;
}

double Game::troopsInAttacks(int nation) const
{
    double s = 0;
    for (const Attack& a : _attacks)
        if (a.attacker == nation) s += a.troops;
    return s;
}

std::uint64_t Game::stateHash() const
{
    std::uint64_t h = 1469598103934665603ULL;
    auto mix = [&h](const void* p, size_t n)
    {
        const unsigned char* b = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i)
        {
            h ^= b[i];
            h *= 1099511628211ULL;
        }
    };
    for (int i = 0; i < _map.size(); ++i)
    {
        const Tile& t = _map.tile(i);
        mix(&t.owner, sizeof(t.owner));
        mix(&t.building, sizeof(t.building));
    }
    for (const Nation& n : _nations)
    {
        mix(&n.troops, sizeof(n.troops));
        mix(&n.gold, sizeof(n.gold));
        mix(&n.alive, sizeof(n.alive));
    }
    for (const Attack& a : _attacks)
        mix(&a.troops, sizeof(a.troops));
    mix(&_tick, sizeof(_tick));
    return h;
}
