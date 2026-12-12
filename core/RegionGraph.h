#pragma once
// Region graph (spec 3.1 / 5.3): the map is cut into REGION_SIZE x REGION_SIZE blocks.
// Every block that contains land is a node; two nodes are connected if a land tile of one
// touches a land tile of the other. Regions with water only are not nodes.
// Built once per map with a BFS over all land tiles (EN05, use (d)).
// Ownership-dependent data (troops per region, owner shares) is computed by the AI on demand.
#include <vector>

class Map;

struct Region
{
    int id = -1;
    int rx = 0, ry = 0;             // block coordinates (in regions)
    int landTiles = 0;
    double cx = 0, cy = 0;          // centroid of the land tiles (tile coordinates)
    bool isNode = false;            // has at least one land tile
    std::vector<int> neighbors;     // ids of adjacent regions (sorted, unique)
};

class RegionGraph
{
    int _rw = 0, _rh = 0;           // grid size in regions
    int _mapW = 0;
    std::vector<Region> _regions;
public:
    void build(const Map& map);

    int regionsWide() const { return _rw; }
    int regionsHigh() const { return _rh; }
    int count() const { return (int)_regions.size(); }
    const Region& region(int id) const { return _regions[id]; }
    const std::vector<Region>& regions() const { return _regions; }

    int regionOfXY(int x, int y) const;
    int regionOf(int tile) const { return regionOfXY(tile % _mapW, tile / _mapW); }
};
