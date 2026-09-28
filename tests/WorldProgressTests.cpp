// Pure data tests: no Renderer instance, window, or OpenGL context required.
#include "../FoxAndRose/WorldMap.h"
#include <cassert>
#include <queue>

int main()
{
    WorldMap map;
    for (unsigned seed = 0; seed < 256; ++seed)
    {
        map.Generate(seed);
        assert(map.regions[0].x < 40 && map.regions[0].y < 56);
        assert(map.regions[7].x < 40 && map.regions[7].y < 56);
        assert(WorldMap::Distance(map.regions[0], map.regions[7]) < 40);
        std::array<bool, WorldMap::Width * WorldMap::Height> reached{};
        std::queue<int> pending;
        int start = int(map.regions[0].y) * WorldMap::Width + int(map.regions[0].x);
        reached[start] = true;
        pending.push(start);
        while (!pending.empty())
        {
            int current = pending.front();
            pending.pop();
            int x = current % WorldMap::Width, y = current / WorldMap::Width;
            for (Vec2 p : {Vec2{x - 1.0f, y + 0.5f},
                           Vec2{x + 1.5f, y + 0.5f},
                           Vec2{x + 0.5f, y - 1.0f},
                           Vec2{x + 0.5f, y + 1.5f}})
            {
                if (!map.Walkable(p))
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
        for (Vec2 p : map.regions)
        {
            assert(reached[int(p.y) * WorldMap::Width + int(p.x)]);
        }
        auto before = map.tiles;
        auto regions = map.regions;
        map.Generate(seed);
        assert(before == map.tiles);
        for (int i = 0; i < 8; ++i)
        {
            assert(regions[i].x == map.regions[i].x && regions[i].y == map.regions[i].y);
        }
    }
    JourneyProgress direct;
    direct.Enter(1);
    assert(!direct.CanLeave());
    direct.Complete(1);
    assert(direct.CanLeave());
    direct.Enter(8);
    assert(direct.ending == JourneyEnding::None);
    direct.Complete(8);
    assert(direct.ending == JourneyEnding::Bad);
    JourneyProgress full;
    for (int chapter : {1, 5, 2, 7, 4, 3, 6, 8})
    {
        full.Enter(chapter);
        full.Complete(chapter);
    }
    assert(full.ending == JourneyEnding::Happy);
    for (int missing = 2; missing <= 7; ++missing)
    {
        JourneyProgress partial;
        for (int i = 1; i <= 8; ++i)
        {
            partial.Enter(i);
            if (i != missing)
            {
                partial.Complete(i);
            }
        }
        assert(partial.ending == JourneyEnding::Bad);
    }
    JourneyProgress visits;
    for (int i = 1; i <= 8; ++i)
    {
        visits.Enter(i);
    }
    visits.Complete(8);
    assert(visits.ending == JourneyEnding::Bad);
}
