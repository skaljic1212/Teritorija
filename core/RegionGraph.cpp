#include "RegionGraph.h"
#include "GameConfig.h"
#include "Map.h"
#include <algorithm>

int RegionGraph::regionOfXY(int x, int y) const
{
    return (y / cfg::REGION_SIZE) * _rw + (x / cfg::REGION_SIZE);
}

void RegionGraph::build(const Map& map)
{
    const int R = cfg::REGION_SIZE;
    _mapW = map.width();
    _rw = (map.width() + R - 1) / R;
    _rh = (map.height() + R - 1) / R;
    _regions.assign(_rw * _rh, Region());
    for (int ry = 0; ry < _rh; ++ry)
        for (int rx = 0; rx < _rw; ++rx)
        {
            Region& r = _regions[ry * _rw + rx];
            r.id = ry * _rw + rx;
            r.rx = rx;
            r.ry = ry;
        }

    // Tile counts and centroids
    for (int i = 0; i < map.size(); ++i)
    {
        if (!map.isLand(i)) continue;
        Region& r = _regions[regionOf(i)];
        r.isNode = true;
        r.landTiles++;
        r.cx += map.xOf(i);
        r.cy += map.yOf(i);
    }
    for (Region& r : _regions)
        if (r.landTiles > 0)
        {
            r.cx /= r.landTiles;
            r.cy /= r.landTiles;
        }

    // BFS over all land tiles; every tile edge that crosses a region boundary
    // becomes a region edge. Each tile is expanded once -> O(tiles).
    std::vector<bool> visited(map.size(), false);
    std::vector<int> queue;
    queue.reserve(map.size());
    for (int s = 0; s < map.size(); ++s)
    {
        if (!map.isLand(s) || visited[s]) continue;     // new land component (map is connected, so once)
        visited[s] = true;
        queue.clear();
        queue.push_back(s);
        for (size_t head = 0; head < queue.size(); ++head)
        {
            int cur = queue[head];
            int rc = regionOf(cur);
            int nb[4];
            int n = map.neighbors(cur, nb);
            for (int k = 0; k < n; ++k)
            {
                int t = nb[k];
                if (!map.isLand(t)) continue;
                int rt = regionOf(t);
                if (rt != rc)
                    _regions[rc].neighbors.push_back(rt);
                if (!visited[t])
                {
                    visited[t] = true;
                    queue.push_back(t);
                }
            }
        }
    }
    for (Region& r : _regions)
    {
        std::sort(r.neighbors.begin(), r.neighbors.end());
        r.neighbors.erase(std::unique(r.neighbors.begin(), r.neighbors.end()), r.neighbors.end());
    }
}
