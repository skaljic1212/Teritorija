#pragma once
// EN05 – Uninformed search: Breadth-First Search (tile grid and region graph).
//   tiles:   map connectivity check, distance-from-border map (multi-source BFS),
//            region-graph construction, reinforcement source for Defend.
//   regions: unweighted route, used as the baseline that A* is compared against.
// EN06 – Informed search: A* on the region graph (weighted by enemy strength).
// Hierarchical search: A* plans the global route over ~100 regions (cheap);
// tile-level choices are made by the attack front (battle::frontier).
#include <functional>
#include <vector>

class Map;
class RegionGraph;

namespace search
{
constexpr int UNREACHED = -1;

struct Stats
{
    int nodesExpanded = 0;      // tiles/regions popped from the queue
    long long micros = 0;       // wall time of the search
};

// Multi-source BFS over 4-connected tiles. A tile is entered only if passable(tile) is true
// (sources are always accepted). Returns distance in steps per tile, UNREACHED if not reached.
// BFS is optimal here because every step costs 1.
std::vector<int> bfsTiles(const Map& map, const std::vector<int>& sources,
                          const std::function<bool(int)>& passable, Stats* stats = nullptr);

// Result of a region search. path[0] is a start region, path.back() the goal.
struct PathResult
{
    bool found = false;
    std::vector<int> path;      // region ids
    double cost = 0;            // sum of entry costs of path[1..]
    Stats stats;
};

// A* over the region graph from any of `starts` (cost 0) to `goal`.
//   g(n) = sum of enterCost[r] for every region entered on the way
//   h(n) = Manhattan distance between region blocks * minimum edge cost (1)
// Regions are blocks on a grid and edges only join side-by-side blocks, so every edge changes
// the Manhattan block distance by exactly 1 and costs >= 1  ->  h never overestimates
// (admissible) and h(a) <= cost(a,b) + h(b) (consistent), so A* returns an optimal path.
PathResult aStarRegions(const RegionGraph& rg, const std::vector<int>& starts, int goal,
                        const std::vector<double>& enterCost);

// Plain BFS on the same graph (ignores costs: fewest regions). Stops when goal is dequeued.
// Its cost is still reported with enterCost so both routes can be compared.
PathResult bfsRegions(const RegionGraph& rg, const std::vector<int>& starts, int goal,
                      const std::vector<double>& enterCost);

// Dijkstra (A* with h = 0): reference optimum used only by the tests.
PathResult dijkstraRegions(const RegionGraph& rg, const std::vector<int>& starts, int goal,
                           const std::vector<double>& enterCost);
} // namespace search
