#pragma once
// Tile map: terrain, owners, buildings, generation and border queries (spec 3.1).
#include <cstdint>
#include <string>
#include <vector>

class Rng;

enum class Terrain : std::uint8_t { Land, Water };
enum class Building : std::uint8_t { None, City, Factory, Shield };

struct Tile
{
    Terrain terrain = Terrain::Land;
    std::int8_t owner = -1;             // -1 = neutral, else nation id
    Building building = Building::None;
    std::uint8_t level = 0;             // stacked buildings on this tile (cities and factories stack; 1 otherwise)
    bool abroad = false;                // outside the country (Bosnia map): never land
};

class Map
{
    int _w = 0;
    int _h = 0;
    std::vector<Tile> _tiles;
public:
    // Area that contains all land of a nation. It only grows (lost land does not shrink it), so it is
    // cheap to keep up to date; searches scan it instead of the whole map.
    struct Box { int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1; };
private:
    std::vector<Box> _boxes;            // per nation id
public:
    Map(int w = 0, int h = 0);

    // Test helper: '.' neutral land, '~' water, '0'..'9' land owned by that nation.
    static Map fromAscii(const std::vector<std::string>& rows);

    int width() const { return _w; }
    int height() const { return _h; }
    int size() const { return (int)_tiles.size(); }
    int idx(int x, int y) const { return y * _w + x; }
    int xOf(int i) const { return i % _w; }
    int yOf(int i) const { return i / _w; }
    bool inBounds(int x, int y) const { return x >= 0 && y >= 0 && x < _w && y < _h; }

    const Tile& tile(int i) const { return _tiles[i]; }
    Tile& tile(int i) { return _tiles[i]; }
    bool isLand(int i) const { return _tiles[i].terrain == Terrain::Land; }
    int owner(int i) const { return _tiles[i].owner; }
    void setTileOwner(int i, int nation);       // the only way to change an owner (keeps the boxes valid)
    Box ownerBox(int nation) const { return nation >= 0 && nation < (int)_boxes.size() ? _boxes[nation] : Box(); }

    // 4-neighbourhood; writes up to 4 indices into out, returns count.
    int neighbors(int i, int out[4]) const;

    // Owned land tile that touches land of a different owner (or neutral).
    // Water and the map edge do not make a border.
    bool isBorder(int i) const;

    // true if tile i (any owner) touches land owned by nation n
    bool touchesOwner(int i, int n) const;

    int landCount() const;

    // Lakes as noisy ellipses; retried until all land is connected (BFS check).
    // Returns the number of lake ellipses placed (they may merge).
    int generate(Rng& rng);
    // Map of Bosnia and Herzegovina (BosniaMap.cpp). Returns the number of lakes.
    int generateBosnia();
    // Name of the nearest municipality not in `taken` (Bosnia map only).
    std::string bosniaMunicipality(int tile, const std::vector<std::string>& taken) const;
    // Names of the real cities nearest to the given tiles, each city used once (Bosnia map only).
    std::vector<std::string> bosniaCityNames(const std::vector<int>& tiles) const;

    bool landConnected() const;          // BFS from one land tile reaches all land?
    int waterComponents() const;         // number of separate lakes after merging
    void removeLandIslands();            // land components up to LAND_ISLAND_MAX_PERCENT of the map -> water
    void removeWaterSpecks();            // water components smaller than LAKE_MIN_TILES -> land
};
