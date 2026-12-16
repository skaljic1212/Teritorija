#include "Game.h"
#include "GameConfig.h"
#include <algorithm>
#include <set>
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
    _alliances.clear();
    _offers.clear();
    _askAgain.assign(_numNations + _numTribes, 0);
    _botAskAgain.assign(_numNations + _numTribes, 0);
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
        n.troops = baseCap(i) * cfg::START_SHARE;
        n.gold = cfg::START_GOLD;
        if (!n.isHuman)
        {
            // Personalities in turn: aggressive, economic, cautious, ...
            // In bots-only games the rotation also shifts with the seed so that over many
            // seeds every personality plays from every slot (fair statistics in test 6).
            int k = (botIndex + (_humanId < 0 ? (int)(seed % 3) : 0)) % 3;
            Personality p = Personality::make((PersonalityType)k);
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

int Game::pickSpawn(const std::vector<int>& spawns, double minDist, int r2)
{
    const double wanted = minDist;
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
            // a full circle of free land; given up only when the map is too crowded for it
            if (farEnough && (minDist < 0.5 * wanted || circleFree(t, r2))) return t;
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
        int spawn = pickSpawn(spawns, n.isTribe ? cfg::TRIBE_SPAWN_MIN_DIST : cfg::SPAWN_MIN_DIST,
                              n.isTribe ? cfg::TRIBE_START_R2 : cfg::START_R2);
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

// Best-first search by distance from the spawn: always takes the nearest free tile, so the area is a
// circle; at water or a border it keeps its size by growing on the other sides. The distance is
// divided by a wobble that depends on the angle, which gives the edge its hand-drawn look. The wobble
// comes from (seed, nation) only, so the preview under the mouse keeps its shape while it moves.
std::vector<int> Game::startArea(int nation, int spawn, int tiles) const
{
    Rng shape(seed() * 2654435761u + (std::uint32_t)nation * 7919u);     // own generator: the game's dice are not touched
    const double TWO_PI = 6.283185307179586;
    const double p2 = shape.uniform(0.0, TWO_PI), p3 = shape.uniform(0.0, TWO_PI);
    std::vector<int> out;
    const int x0 = _map.xOf(spawn), y0 = _map.yOf(spawn);
    auto dist = [&](int t)
    {
        const double dx = _map.xOf(t) - x0, dy = _map.yOf(t) - y0, a = std::atan2(dy, dx);
        return std::sqrt(dx * dx + dy * dy) / (1.0 + cfg::START_WOBBLE_2 * std::sin(2 * a + p2) + cfg::START_WOBBLE_3 * std::sin(3 * a + p3));
    };
    std::set<std::pair<double, int>> open;      // (distance, tile): ordered and without duplicates
    std::set<int> seen{spawn};
    open.insert({0.0, spawn});
    while ((int)out.size() < tiles && !open.empty())
    {
        const int t = open.begin()->second;
        open.erase(open.begin());
        if (!_map.isLand(t) || _map.owner(t) >= 0) continue;
        out.push_back(t);
        int nb[4];
        const int c = _map.neighbors(t, nb);
        for (int j = 0; j < c; ++j)
            if (seen.insert(nb[j]).second) open.insert({dist(nb[j]), nb[j]});
    }
    return out;
}

bool Game::circleFree(int tile, int r2) const
{
    const int x0 = _map.xOf(tile), y0 = _map.yOf(tile);
    for (int dy = -r2; dy <= r2; ++dy)
    {
        if (dy * dy > r2) continue;
        for (int dx = -r2; dx <= r2; ++dx)
        {
            if (dx * dx + dy * dy > r2) continue;
            if (!_map.inBounds(x0 + dx, y0 + dy)) return false;
            const int i = _map.idx(x0 + dx, y0 + dy);
            if (!_map.isLand(i) || _map.owner(i) >= 0) return false;
        }
    }
    return true;
}

void Game::growBlob(int nation, int spawn, int tiles)
{
    for (int t : startArea(nation, spawn, tiles)) setOwner(t, nation);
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
    _map.setTileOwner(tile, newOwner);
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
    stepDiplomacy();
    if (_botsEnabled) _scan.build(*this);
    if (_botsEnabled)   // every bot at its own, slightly irregular moments
        for (auto& b : _bots)
        {
            if (!b) continue;
            if (!_nations[b->id()].alive || !b->wakesUp(_tick)) continue;
            b->think(*this);
            const int every = cfg::BOT_THINK_INTERVAL[(int)_difficulty];
            b->sleepUntil(_tick + _rng.uniformInt(every * 7 / 10, every * 13 / 10));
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

// Tribes follow one fixed rule (no search): spread into neutral land until none is left next to them.
// While a tribe has more than TRIBE_EXPAND_READY of its start troops it sends TRIBE_EXPAND_SHARE of them
// every TRIBE_THINK_INTERVAL ticks; after that it keeps spreading slowly without paying, so that the
// map always fills up and the tribe still has some troops to defend itself.
void Game::stepTribes()
{
    for (int id = _numNations; id < _numNations + _numTribes; ++id)
    {
        const Nation& n = _nations[id];
        if (!n.alive) continue;
        const bool pays = n.troops >= cfg::TRIBE_EXPAND_READY * troopCap(id);
        if ((_tick + id) % (pays ? cfg::TRIBE_THINK_INTERVAL : cfg::TRIBE_SPREAD_INTERVAL) != 0) continue;
        battle::frontier(_map, id, -1, _frontScratch);
        if (_frontScratch.empty()) continue;
        if (pays)
        {
            issueAttack(id, _frontScratch.front(), cfg::TRIBE_EXPAND_SHARE, -1);
            continue;
        }
        // tiles with more own neighbours go first, so the area stays round
        for (int tile : _frontScratch)
        {
            int nb[4], cnt = _map.neighbors(tile, nb), own = 0;
            for (int j = 0; j < cnt; ++j) own += _map.owner(nb[j]) == id;
            if (_rng.uniform() < cfg::TRIBE_SPREAD_SHARE * own) setOwner(tile, id);
        }
    }
}

// ------------------------------------------------------------------ alliances

bool Game::allied(int a, int b) const { return allianceTicksLeft(a, b) > 0; }

long Game::allianceTicksLeft(int a, int b) const
{
    for (const Alliance& x : _alliances)
        if ((x.a == a && x.b == b) || (x.a == b && x.b == a)) return std::max(0L, x.until - _tick);
    return 0;
}

int Game::allies(int nation) const
{
    int c = 0;
    for (const Alliance& x : _alliances) c += x.a == nation || x.b == nation;
    return c;
}

void Game::makeAlliance(int a, int b)
{
    _alliances.push_back({a, b, _tick + cfg::ALLIANCE_TICKS});
    _offers.erase(std::remove_if(_offers.begin(), _offers.end(), [a, b](const Offer& o)
                                 { return (o.from == a && o.to == b) || (o.from == b && o.to == a); }), _offers.end());
    // the fighting between the two stops, the troops go home
    std::vector<int> ids;
    for (const Attack& x : _attacks)
        if (x.active && ((x.attacker == a && x.target == b) || (x.attacker == b && x.target == a))) ids.push_back(x.id);
    for (int id : ids) cancelAttack(id);
    _notices.push_back({Notice::Type::AllianceMade, a, b, 0, -1, _tick});
}

Game::OfferResult Game::offerAlliance(int from, int to)
{
    const int N = (int)_nations.size();
    if (_state != State::Running || _awaitingSpawn || from < 0 || to < 0 || from >= N || to >= N || from == to) return OfferResult::NotPossible;
    if (!_nations[from].alive || !_nations[to].alive || _nations[from].isTribe || _nations[to].isTribe) return OfferResult::NotPossible;
    if (allied(from, to)) return OfferResult::AlreadyAllied;
    for (const Offer& o : _offers)
    {
        if (o.from == from && o.to == to) return OfferResult::Waiting;
        if (o.from == to && o.to == from) { makeAlliance(from, to); return OfferResult::Made; }     // both want it
    }
    if (from == _humanId)
    {
        if (_tick < _askAgain[to]) return OfferResult::TooSoon;
        _askAgain[to] = _tick + cfg::OFFER_AGAIN_TICKS;
    }
    _offers.push_back({from, to, _tick + cfg::OFFER_TICKS, _tick + _rng.uniformInt(cfg::OFFER_ANSWER_MIN, cfg::OFFER_ANSWER_MAX)});
    return OfferResult::Sent;
}

bool Game::answerOffer(int from, int to, bool accept)
{
    for (size_t i = 0; i < _offers.size(); ++i)
    {
        if (_offers[i].from != from || _offers[i].to != to) continue;
        _offers.erase(_offers.begin() + i);
        if (accept) makeAlliance(from, to);
        else _notices.push_back({Notice::Type::AllianceRefused, to, from, 0, -1, _tick});
        return true;
    }
    return false;
}

void Game::breakAlliance(int by, int other)
{
    for (size_t i = 0; i < _alliances.size(); ++i)
    {
        const Alliance x = _alliances[i];
        if (!((x.a == by && x.b == other) || (x.a == other && x.b == by))) continue;
        _alliances.erase(_alliances.begin() + i);
        _nations[by].betrayals++;           // the others remember it
        _notices.push_back({Notice::Type::AllianceBroken, by, other, 0, -1, _tick});
        return;
    }
}

// Ends old alliances and requests, lets the bots answer the player and ask for an alliance themselves.
void Game::stepDiplomacy()
{
    if (_humanId < 0) return;               // bots-only games have no alliances
    for (size_t i = 0; i < _alliances.size();)
    {
        const Alliance x = _alliances[i];
        const bool bothAlive = _nations[x.a].alive && _nations[x.b].alive;
        if (bothAlive && x.until > _tick) { ++i; continue; }
        _alliances.erase(_alliances.begin() + i);
        if (bothAlive) _notices.push_back({Notice::Type::AllianceEnded, x.a, x.b, 0, -1, _tick});
    }
    _offers.erase(std::remove_if(_offers.begin(), _offers.end(), [this](const Offer& o)
                                 { return o.expires <= _tick || !_nations[o.from].alive || !_nations[o.to].alive; }), _offers.end());
    if (!_botsEnabled) return;

    const std::vector<Offer> waiting = _offers;
    for (const Offer& o : waiting)
        if (o.to != _humanId && _bots[o.to] && o.answerAt <= _tick)
        {
            const double p = 1.0 / (1.0 + std::exp(-(_bots[o.to]->allianceScore(*this, o.from) - cfg::ALLY_YES) / cfg::ALLY_SOFT));
            answerOffer(o.from, o.to, _rng.chance(p));
        }

    if (_bots[_humanId] || !_nations[_humanId].alive || _tick < cfg::BOT_OFFER_START) return;    // autopilot: nobody reads letters
    for (int id = 0; id < _numNations; ++id)
    {
        if (id == _humanId || !_nations[id].alive || (_tick + id * 5) % cfg::BOT_OFFER_INTERVAL != 0) continue;
        if (_tick < _botAskAgain[id] || allied(id, _humanId)) continue;
        int open = 0;
        bool between = false;
        for (const Offer& o : _offers)
        {
            open += o.to == _humanId;
            between = between || o.from == id || o.to == id;
        }
        if (between || open >= cfg::BOT_OFFERS_MAX) continue;
        battle::frontier(_map, id, _humanId, _frontScratch);
        if (_frontScratch.empty()) continue;        // only neighbours ask
        if (_bots[id]->allianceScore(*this, _humanId) < cfg::ALLY_YES || !_rng.chance(cfg::BOT_OFFER_CHANCE)) continue;
        _botAskAgain[id] = _tick + cfg::BOT_OFFER_AGAIN_TICKS;
        offerAlliance(id, _humanId);
    }
}

void Game::stepEconomy()
{
    for (Nation& n : _nations)
    {
        if (!n.alive) continue;
        n.troops = std::max(0.0, n.troops + growthPerTick(n.id));
        n.gold = std::min(cfg::GOLD_MAX, n.gold + goldPerTick(n.id));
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
            // the troops standing on the tile are lost with it (else the same army would get denser on less land)
            def.troops = std::max(0.0, def.troops - D);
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
            _nations[a.attacker].gold += cfg::ENEMY_TILE_GOLD;      // every tile taken from an enemy pays
            a.goldGained += cfg::ENEMY_TILE_GOLD;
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
    if (target >= 0 && allied(attacker, target)) return -1;     // break the alliance first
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
    if (b == Building::Shield)                  // own ladder: 50k, 100k, 150k, 200k, 250k (max)
        return std::min(cfg::SHIELD_COST_MAX, cfg::SHIELD_COST + cfg::SHIELD_COST_STEP * owned);
    if (b == Building::City && n.capitalTile >= 0) --owned;     // the capital was free
    return cfg::BUILD_COSTS[std::clamp(owned, 0, cfg::BUILD_COST_STEPS - 1)];
}

int Game::goldPerTick(int nation) const
{
    const Nation& n = _nations[nation];
    const long long g = cfg::BASE_INCOME + (long long)cfg::FACTORY_INCOME * n.factories + (long long)cfg::CITY_INCOME * cityLevels(nation);
    return (int)std::min<long long>(g, cfg::GOLD_MAX);
}

double Game::landShare(int nation) const
{
    return _landTiles ? double(_nations[nation].tiles) / _landTiles : 0.0;
}

int Game::cityLevels(int nation) const
{
    const Nation& n = _nations[nation];
    return std::max(0, n.cities - (n.capitalTile >= 0 ? 1 : 0));
}

double Game::baseCap(int nation) const
{
    return _nations[nation].isHuman ? cfg::PLAYER_BASE_CAP : cfg::BOT_BASE_CAP[(int)_difficulty];
}

double Game::troopCap(int nation) const
{
    const Nation& n = _nations[nation];
    if (n.isTribe) return cfg::TRIBE_START_TROOPS;
    return baseCap(nation) + cityLevels(nation) * cfg::CAP_PER_CITY + std::max(0, n.tiles - cfg::START_TILES) * cfg::CAP_PER_TILE;
}

double Game::growthPerTick(int nation) const
{
    if (_nations[nation].isTribe) return 0;         // tribes never get new troops
    const double troops = _nations[nation].troops, cap = troopCap(nation);
    if (cap <= 0) return 0;
    const double small = std::min(1.0, double(_nations[nation].tiles) / cfg::START_TILES);
    const double speed = _nations[nation].isHuman ? 1.0 : cfg::BOT_GROWTH[(int)_difficulty];
    return (cfg::GROWTH_BASE + std::pow(troops, cfg::GROWTH_EXP) / cfg::GROWTH_DIV) * (1.0 - troops / cap) * small * speed;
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
