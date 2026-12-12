// EN05 – Breadth-First Search, EN06 – A* (see Search.h)
#include "Search.h"
#include "../Map.h"
#include "../RegionGraph.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <queue>

namespace search
{
std::vector<int> bfsTiles(const Map& map, const std::vector<int>& sources,
                          const std::function<bool(int)>& passable, Stats* stats)
{
    auto t0 = std::chrono::steady_clock::now();
    std::vector<int> dist(map.size(), UNREACHED);
    std::vector<int> queue;                 // vector + head index = FIFO without reallocations
    queue.reserve(map.size());
    for (int s : sources)
        if (dist[s] == UNREACHED)
        {
            dist[s] = 0;
            queue.push_back(s);
        }

    int expanded = 0;
    for (size_t head = 0; head < queue.size(); ++head)
    {
        int cur = queue[head];
        ++expanded;
        int nb[4];
        int n = map.neighbors(cur, nb);
        for (int k = 0; k < n; ++k)
        {
            int nx = nb[k];
            if (dist[nx] != UNREACHED || !passable(nx)) continue;
            dist[nx] = dist[cur] + 1;       // first visit = shortest (all edges cost 1)
            queue.push_back(nx);
        }
    }

    if (stats)
    {
        stats->nodesExpanded = expanded;
        stats->micros = std::chrono::duration_cast<std::chrono::microseconds>(
                            std::chrono::steady_clock::now() - t0).count();
    }
    return dist;
}

static long long microsSince(std::chrono::steady_clock::time_point t0)
{
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
}

static void rebuildPath(const std::vector<int>& parent, int goal, std::vector<int>& out)
{
    out.clear();
    for (int r = goal; r != -1; r = parent[r]) out.push_back(r);
    std::reverse(out.begin(), out.end());
}

// Shared best-first search: A* when useHeuristic, Dijkstra otherwise.
static PathResult bestFirst(const RegionGraph& rg, const std::vector<int>& starts, int goal,
                            const std::vector<double>& enterCost, bool useHeuristic)
{
    auto t0 = std::chrono::steady_clock::now();
    PathResult res;
    const int n = rg.count();
    const Region& G = rg.region(goal);
    auto h = [&](int r) -> double
    {
        if (!useHeuristic) return 0.0;
        const Region& R = rg.region(r);
        return std::abs(R.rx - G.rx) + std::abs(R.ry - G.ry);   // * min edge cost (= 1)
    };

    std::vector<double> g(n, 1e300);
    std::vector<int> parent(n, -1);
    std::vector<bool> closed(n, false);
    using Item = std::pair<double, int>;    // (f = g + h, region)
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    for (int s : starts)
    {
        if (!rg.region(s).isNode) continue;
        g[s] = 0;
        open.push({h(s), s});
    }
    while (!open.empty())
    {
        int cur = open.top().second;
        open.pop();
        if (closed[cur]) continue;          // stale queue entry
        closed[cur] = true;
        res.stats.nodesExpanded++;
        if (cur == goal)
        {
            res.found = true;
            res.cost = g[cur];
            rebuildPath(parent, goal, res.path);
            break;
        }
        for (int nb : rg.region(cur).neighbors)
        {
            if (closed[nb]) continue;
            double ng = g[cur] + enterCost[nb];
            if (ng < g[nb])
            {
                g[nb] = ng;
                parent[nb] = cur;
                open.push({ng + h(nb), nb});
            }
        }
    }
    res.stats.micros = microsSince(t0);
    return res;
}

PathResult aStarRegions(const RegionGraph& rg, const std::vector<int>& starts, int goal,
                        const std::vector<double>& enterCost)
{
    return bestFirst(rg, starts, goal, enterCost, true);
}

PathResult dijkstraRegions(const RegionGraph& rg, const std::vector<int>& starts, int goal,
                           const std::vector<double>& enterCost)
{
    return bestFirst(rg, starts, goal, enterCost, false);
}

PathResult bfsRegions(const RegionGraph& rg, const std::vector<int>& starts, int goal,
                      const std::vector<double>& enterCost)
{
    auto t0 = std::chrono::steady_clock::now();
    PathResult res;
    const int n = rg.count();
    std::vector<int> parent(n, -1);
    std::vector<bool> seen(n, false);
    std::vector<int> queue;
    queue.reserve(n);
    for (int s : starts)
        if (rg.region(s).isNode && !seen[s])
        {
            seen[s] = true;
            queue.push_back(s);
        }
    for (size_t head = 0; head < queue.size(); ++head)
    {
        int cur = queue[head];
        res.stats.nodesExpanded++;
        if (cur == goal)
        {
            res.found = true;
            rebuildPath(parent, goal, res.path);
            for (size_t i = 1; i < res.path.size(); ++i) res.cost += enterCost[res.path[i]];
            break;
        }
        for (int nb : rg.region(cur).neighbors)
            if (!seen[nb])
            {
                seen[nb] = true;
                parent[nb] = cur;
                queue.push_back(nb);
            }
    }
    res.stats.micros = microsSince(t0);
    return res;
}
} // namespace search
