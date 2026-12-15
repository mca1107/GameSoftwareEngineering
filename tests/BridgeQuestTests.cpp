// Data-only regression checks; no game window or Renderer instance is needed.
#include "../FoxAndRose/WorldMap.h"
#include <cassert>
#include <queue>

static bool Reachable(const WorldMap& map, Vec2 destination)
{
    static std::array<bool, WorldMap::Width * WorldMap::Height> reached;
    reached.fill(false);
    std::queue<int> pending;
    int start = int(map.regions[0].y) * WorldMap::Width + int(map.regions[0].x);
    pending.push(start);
    reached[start] = true;
    while (!pending.empty())
    {
        int cell = pending.front();
        pending.pop();
        int x = cell % WorldMap::Width, y = cell / WorldMap::Width;
        for (Vec2 p : {Vec2{x - 0.5f, y + 0.5f},
                       Vec2{x + 1.5f, y + 0.5f},
                       Vec2{x + 0.5f, y - 0.5f},
                       Vec2{x + 0.5f, y + 1.5f}})
        {
            if (!map.Walkable(p, 0.28f))
            {
                continue;
            }
            int next = int(p.y) * WorldMap::Width + int(p.x);
            if (!reached[next])
            {
                reached[next] = true;
                pending.push(next);
            }
        }
    }
    return reached[int(destination.y) * WorldMap::Width + int(destination.x)];
}

int main()
{
    static WorldMap map;
    for (unsigned seed = 0; seed < 64; ++seed)
    {
        map.Generate(seed);
        assert(map.villages.size() == 2);
        assert(!Reachable(map, map.regions[1]));
        for (Vec2 p : {map.villages[0].center,
                       map.villages[1].center,
                       map.ruinReward,
                       map.logs[0],
                       map.logs[1],
                       Vec2{163, 120}})
        {
            assert(Reachable(map, p));
        }
        assert(map.At(44, 216) == WorldTerrain::Bridge);
        assert(map.At(90, 216) == WorldTerrain::River);
        assert(map.At(170, 120) == WorldTerrain::River);
        assert(!map.Walkable({29, 120}));
        assert(!map.Walkable({200, 140}));
        assert(!map.RepairBridge());
        map.bridgeQuest = true;
        for (int source : {4, 1, 3, 0})
        {
            assert(map.CollectBridgeMaterial(source));
            assert(!map.CollectBridgeMaterial(source));
        }
        assert(map.timber == 3 && map.rope == 1);
        assert(!map.RepairBridge());
        assert(map.CollectBridgeMaterial(2));
        assert(!map.RepairBridge());
        assert(map.timber == 3 && map.rope == 2);
        map.bridgeBossDefeated = true;
        assert(map.RepairBridge());
        assert(map.timber == 0 && map.rope == 0);
        assert(!map.RepairBridge());
        assert(Reachable(map, map.regions[1]));
        map.Generate(seed);
        assert(!map.bridgeBossDefeated);
        assert(!map.bridgeQuest && !map.bridgeRepaired && map.timber == 0 && map.rope == 0);
    }
}
