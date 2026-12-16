#include "Map.h"
#include "GameConfig.h"
#include "Rng.h"
#include "ai/Search.h"

Map::Map(int w, int h) : _w(w), _h(h), _tiles((size_t)w * h) {}

Map Map::fromAscii(const std::vector<std::string>& rows)
{
    int h = (int)rows.size();
    int w = h ? (int)rows[0].size() : 0;
    Map m(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            char c = rows[y][x];
            Tile& t = m.tile(m.idx(x, y));
            if (c == '~')
                t.terrain = Terrain::Water;
            else if (c >= '0' && c <= '9')
                m.setTileOwner(m.idx(x, y), c - '0');
        }
    return m;
}

int Map::neighbors(int i, int out[4]) const
{
    int x = xOf(i), y = yOf(i), n = 0;
    if (x > 0) out[n++] = i - 1;
    if (x < _w - 1) out[n++] = i + 1;
    if (y > 0) out[n++] = i - _w;
    if (y < _h - 1) out[n++] = i + _w;
    return n;
}

bool Map::isBorder(int i) const
{
    int own = owner(i);
    if (own < 0 || !isLand(i)) return false;
    int nb[4];
    int n = neighbors(i, nb);
    for (int k = 0; k < n; ++k)
        if (isLand(nb[k]) && owner(nb[k]) != own)
            return true;
    return false;
}

bool Map::touchesOwner(int i, int nation) const
{
    int nb[4];
    int n = neighbors(i, nb);
    for (int k = 0; k < n; ++k)
        if (isLand(nb[k]) && owner(nb[k]) == nation)
            return true;
    return false;
}

int Map::landCount() const
{
    int c = 0;
    for (const Tile& t : _tiles)
        if (t.terrain == Terrain::Land) ++c;
    return c;
}

bool Map::landConnected() const
{
    int start = -1;
    for (int i = 0; i < size() && start < 0; ++i)
        if (isLand(i)) start = i;
    if (start < 0) return false;
    auto dist = search::bfsTiles(*this, {start}, [this](int t) { return isLand(t); });
    for (int i = 0; i < size(); ++i)
        if (isLand(i) && dist[i] == search::UNREACHED)
            return false;
    return true;
}

int Map::waterComponents() const
{
    std::vector<bool> seen(size(), false);
    int comps = 0;
    for (int i = 0; i < size(); ++i)
    {
        if (isLand(i) || seen[i]) continue;
        ++comps;
        auto dist = search::bfsTiles(*this, {i}, [this](int t) { return !isLand(t); });
        for (int k = 0; k < size(); ++k)
            if (dist[k] != search::UNREACHED) seen[k] = true;
    }
    return comps;
}

void Map::removeWaterSpecks()
{
    // The per-tile noise can leave 1-3 tile puddles next to a shore; they look like noise,
    // not lakes, so they are turned back into land.
    std::vector<bool> seen(size(), false);
    for (int i = 0; i < size(); ++i)
    {
        if (isLand(i) || seen[i]) continue;
        auto dist = search::bfsTiles(*this, {i}, [this](int t) { return !isLand(t); });
        std::vector<int> comp;
        for (int k = 0; k < size(); ++k)
            if (dist[k] != search::UNREACHED) { seen[k] = true; comp.push_back(k); }
        if ((int)comp.size() < cfg::LAKE_MIN_TILES)
            for (int k : comp)
            {
                _tiles[k].terrain = Terrain::Land;
                _tiles[k].abroad = false;
            }
    }
}

void Map::removeLandIslands()
{
    // Noise inside big lakes can leave small land islands that are cut off from the mainland.
    // Unreachable land would break "land is connected", so small islands are flooded.
    int maxIsland = size() * cfg::LAND_ISLAND_MAX_PERCENT / 100;
    std::vector<bool> seen(size(), false);
    for (int i = 0; i < size(); ++i)
    {
        if (!isLand(i) || seen[i]) continue;
        auto dist = search::bfsTiles(*this, {i}, [this](int t) { return isLand(t); });
        std::vector<int> comp;
        for (int k = 0; k < size(); ++k)
            if (dist[k] != search::UNREACHED) { seen[k] = true; comp.push_back(k); }
        if ((int)comp.size() <= maxIsland)
            for (int k : comp) _tiles[k].terrain = Terrain::Water;
    }
}

int Map::generate(Rng& rng)
{
    int lakes = 0;
    for (int attempt = 0; attempt < cfg::MAPGEN_MAX_TRIES; ++attempt)
    {
        for (Tile& t : _tiles) t = Tile();
        lakes = rng.uniformInt(cfg::LAKES_MIN, cfg::LAKES_MAX);
        for (int l = 0; l < lakes; ++l)
        {
            int rx = rng.uniformInt(cfg::LAKE_RX_MIN, cfg::LAKE_RX_MAX);
            int ry = rng.uniformInt(cfg::LAKE_RY_MIN, cfg::LAKE_RY_MAX);
            int cx = rng.uniformInt(rx, _w - 1 - rx);
            int cy = rng.uniformInt(ry, _h - 1 - ry);
            for (int y = cy - ry - 1; y <= cy + ry + 1; ++y)
                for (int x = cx - rx - 1; x <= cx + rx + 1; ++x)
                {
                    if (!inBounds(x, y)) continue;
                    double dx = double(x - cx) / rx, dy = double(y - cy) / ry;
                    // per-tile noise on the ellipse radius makes the shore ragged
                    double noise = rng.uniform(-cfg::LAKE_NOISE, cfg::LAKE_NOISE);
                    if (dx * dx + dy * dy < 1.0 + noise)
                        _tiles[idx(x, y)].terrain = Terrain::Water;
                }
        }
        removeWaterSpecks();
        removeLandIslands();
        if (landConnected())
            return lakes;
    }
    // Should practically never happen; fall back to an all-land map so the game still works.
    for (Tile& t : _tiles) t = Tile();
    return 0;
}

void Map::setTileOwner(int i, int nation)
{
    _tiles[i].owner = (std::int8_t)nation;
    if (nation < 0) return;
    if (nation >= (int)_boxes.size()) _boxes.resize(nation + 1);
    Box& b = _boxes[nation];
    const int x = xOf(i), y = yOf(i);
    b.x0 = std::min(b.x0, x); b.x1 = std::max(b.x1, x);
    b.y0 = std::min(b.y0, y); b.y1 = std::max(b.y1, y);
}
