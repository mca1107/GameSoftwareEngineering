#pragma once
#include "Renderer.h"
#include "ArchitectureModels.h"
#include "WildernessExitModels.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>
#include <string>
#include <utility>

enum class WorldTerrain
{
    Meadow,
    Forest,
    Rock,
    River,
    Ruin,
    Road,
    Bridge
};
enum class FieldShape
{
    Pine,
    RoundTree,
    Boulder,
    Building,
    Wall,
    Floor,
    Grass,
    Rubble,
    Crates,
    Chapter1Exit,
    Chapter1ExitFloor
};

struct FieldObject
{
    Vec2 p;
    FieldShape shape;
    float w, d, h;
    unsigned variation;
    bool solid;
};

// Temporary menu-only bypass; ordinary region exits still require story completion.
constexpr bool DebugChapterBookmarks = false;

inline const wchar_t* ChapterTitle(int chapter)
{
    static const wchar_t* titles[] = {L"모험의 시작",
                                      L"왕",
                                      L"허영심 많은 사람",
                                      L"술꾼",
                                      L"사업가",
                                      L"가로등지기",
                                      L"지리학자",
                                      L"장미에게로"};
    return chapter >= 1 && chapter <= 8 ? titles[chapter - 1] : L"야생 지대";
}

struct WorldMap
{
    struct Village
    {
        Vec2 center;
        std::string name, atmosphere;
        int buildings = 0, residents = 0;
    };

    static constexpr float VillageHalfSize = 14;

    static const wchar_t* VillageTitle(int index)
    {
        static const wchar_t* names[] = {L"솔그늘 마을", L"물버들 마을"};
        return index >= 0 && index < 2 ? names[index] : L"야생 지대";
    }

    std::array<Village, 2> villages;
    static constexpr int Width = 480;
    static constexpr int Height = 336;
    static constexpr int BucketSize = 8;
    static constexpr int Columns = Width / BucketSize;
    static constexpr int Rows = Height / BucketSize;
    std::array<WorldTerrain, Width * Height> tiles{};
    std::array<Vec2, 8> regions{};
    std::vector<FieldObject> objects;
    std::array<std::vector<int>, Columns * Rows> buckets;
    // Collision queries only visit buckets actually covered by each solid footprint.
    std::vector<std::vector<int>> solids;
    std::vector<Vec2> lootSites;
    unsigned seed = 0;

    Vec2 Chapter1Spawn() const
    {
        return {regions[0].x + 3, regions[0].y};
    }

    Vec2 bridge{170, 120}, ruinReward{55, 294};
    std::array<Vec2, 2> logs{};
    std::array<bool, 5> rewards{};
    bool trailFinished = false;
    bool trailQuest = false, bridgeQuest = false, bridgeRepaired = false;
    bool bridgeBossDefeated = false;
    int timber = 0, rope = 0;
    int forestQuest = 0, rescueQuest = 0, forestKills = 0;
    bool leoSeen = false;

    static bool Enclosure(Vec2 p, float r = 0)
    {
        return p.x >= 124 - r && p.x <= 161 + r && p.y <= 68 + r;
    }

    bool InPlayableArea(Vec2 p, float radius = 0) const
    {
        return p.x >= 30 + radius && p.x <= 224 - radius && p.y >= 24 + radius &&
               p.y <= 300 - radius &&
               (p.x <= 174 - radius || (p.y >= 75 + radius && p.y <= 135 - radius));
    }

    bool CollectBridgeMaterial(int source)
    {
        if (source < 0 || source >= int(rewards.size()) || rewards[source])
        {
            return false;
        }
        rewards[source] = true;
        if (bridgeRepaired)
            return false;
        if (source == 0 || source >= 3)
        {
            timber = (std::min)(3, timber + 1);
        }
        else
        {
            rope = (std::min)(2, rope + 1);
        }
        return true;
    }

    bool RepairBridge()
    {
        if (!bridgeQuest || bridgeRepaired || !bridgeBossDefeated || timber < 3 || rope < 2)
        {
            return false;
        }
        timber -= 3;
        rope -= 2;
        bridgeRepaired = true;
        for (int y = 117; y <= 123; ++y)
        {
            for (int x = 165; x <= 174; ++x)
            {
                tiles[y * Width + x] = WorldTerrain::Bridge;
            }
        }
        return true;
    }

    WorldMap()
    {
        Generate(0);
    }

    static float Distance(Vec2 a, Vec2 b)
    {
        float x = a.x - b.x, y = a.y - b.y;
        return std::sqrt(x * x + y * y);
    }

    int VillageAt(Vec2 p) const
    {
        for (int i = 0; i < int(villages.size()); ++i)
        {
            const auto c = villages[i].center;
            if (std::abs(p.x - c.x) <= VillageHalfSize && std::abs(p.y - c.y) <= VillageHalfSize)
            {
                return i;
            }
        }
        return -1;
    }

    bool NearVillage(Vec2 p) const
    {
        for (const auto& village : villages)
        {
            if (std::abs(p.x - village.center.x) <= VillageHalfSize + 6 &&
                std::abs(p.y - village.center.y) <= VillageHalfSize + 6)
            {
                return true;
            }
        }
        return false;
    }

    bool DecorationClear(const FieldObject& o) const
    {
        bool tree = o.shape == FieldShape::Pine || o.shape == FieldShape::RoundTree;
        bool decoration = tree || o.shape == FieldShape::Boulder || o.shape == FieldShape::Crates ||
                          o.shape == FieldShape::Grass || o.shape == FieldShape::Rubble;
        if (!decoration)
        {
            return true;
        }
        // Use the rendered canopy, not just the narrow trunk collision box.
        float w = tree ? 1.6f : o.w, d = tree ? 1.6f : o.d;
        float left = o.p.x - (w - o.w) * 0.5f;
        float top = o.p.y - (d - o.d) * 0.5f;
        float margin = tree ? 2.0f : o.solid ? 1.25f : 0.5f;
        for (const auto& building : objects)
        {
            if (building.shape != FieldShape::Building)
            {
                continue;
            }
            if (left < building.p.x + building.w + margin && left + w > building.p.x - margin &&
                top < building.p.y + building.d + margin && top + d > building.p.y - margin)
            {
                return false;
            }
            // Clear both facade approaches, independent of each model's door orientation.
            float center = building.p.x + building.w * 0.5f;
            if (o.solid && left < center + 2 && left + w > center - 2 &&
                top < building.p.y + building.d + 4 && top + d > building.p.y - 4)
            {
                return false;
            }
        }
        return true;
    }

    WorldTerrain At(int x, int y) const
    {
        if (x < 0 || y < 0 || x >= Width || y >= Height)
            return WorldTerrain::River;
        return tiles[y * Width + x];
    }

    bool Walkable(Vec2 p, float radius = 0) const
    {
        if (!InPlayableArea(p, radius) || Enclosure(p, radius))
        {
            return false;
        }
        if (p.x < 1 + radius || p.y < 1 + radius || p.x >= Width - 1 - radius ||
            p.y >= Height - 1 - radius)
            return false;
        for (int y = int(p.y - radius); y <= int(p.y + radius); ++y)
            for (int x = int(p.x - radius); x <= int(p.x + radius); ++x)
                if (At(x, y) == WorldTerrain::River)
                    return false;
        int left = int(p.x - radius) / BucketSize;
        int right = int(p.x + radius) / BucketSize;
        int top = int(p.y - radius) / BucketSize;
        int bottom = int(p.y + radius) / BucketSize;
        for (int y = top; y <= bottom; ++y)
            for (int x = left; x <= right; ++x)
                for (int id : solids[y * Columns + x])
                {
                    const auto& o = objects[id];
                    if (!o.solid)
                        continue;
                    float nx = (std::max)(o.p.x, (std::min)(p.x, o.p.x + o.w));
                    float ny = (std::max)(o.p.y, (std::min)(p.y, o.p.y + o.d));
                    float dx = p.x - nx, dy = p.y - ny;
                    if (dx * dx + dy * dy <= radius * radius)
                        return false;
                }
        return true;
    }

    bool ClearLine(Vec2 from, Vec2 to, float radius = 0.02f) const
    {
        int steps = (std::max)(1, int(std::ceil(Distance(from, to) / 0.08f)));
        for (int i = 0; i <= steps; ++i)
        {
            float t = float(i) / steps;
            if (!Walkable({from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t}, radius))
                return false;
        }
        return true;
    }

    void Move(Vec2& p, Vec2 delta, float radius = 0.28f) const
    {
        int steps = (std::max)(1, int(std::ceil(Distance({}, delta) / 0.08f)));
        for (int i = 0; i < steps; ++i)
        {
            if (Walkable({p.x + delta.x / steps, p.y}, radius))
                p.x += delta.x / steps;
            if (Walkable({p.x, p.y + delta.y / steps}, radius))
                p.y += delta.y / steps;
        }
    }

    static Color Tint(WorldTerrain t)
    {
        switch (t)
        {
        case WorldTerrain::Forest:
            return {0.25f, 0.34f, 0.23f};
        case WorldTerrain::Rock:
            return {0.43f, 0.45f, 0.42f};
        case WorldTerrain::River:
            return {0.24f, 0.45f, 0.51f};
        case WorldTerrain::Ruin:
            return {0.38f, 0.39f, 0.29f};
        case WorldTerrain::Road:
            return {0.48f, 0.44f, 0.32f};
        case WorldTerrain::Bridge:
            return {0.54f, 0.40f, 0.26f};
        default:
            return {0.37f, 0.43f, 0.28f};
        }
    }

    void Add(FieldObject object)
    {
        int bx = int(object.p.x) / BucketSize, by = int(object.p.y) / BucketSize;
        if (bx < 0 || by < 0 || bx >= Columns || by >= Rows)
            return;
        buckets[by * Columns + bx].push_back(int(objects.size()));
        objects.push_back(object);
    }

    bool Reserved(float x, float y, float w = 1, float d = 1) const
    {
        for (const auto& village : villages)
        {
            const auto c = village.center;
            if (x < c.x + 30 && x + w > c.x - 30 && y < c.y + 30 && y + d > c.y - 30)
            {
                return true;
            }
        }
        for (size_t i = 0; i < regions.size(); ++i)
        {
            Vec2 p = regions[i];
            float radius = i == 0 ? 36.0f : 10.0f;
            if (x < p.x + radius && x + w > p.x - radius && y < p.y + radius &&
                y + d > p.y - radius)
                return true;
        }
        for (int yy = int(y) - 1; yy <= int(y + d) + 1; ++yy)
            for (int xx = int(x) - 1; xx <= int(x + w) + 1; ++xx)
            {
                auto t = At(xx, yy);
                if (t == WorldTerrain::Road || t == WorldTerrain::Bridge ||
                    t == WorldTerrain::River)
                    return true;
            }
        return false;
    }

    void Building(Vec2 p, bool open, unsigned v)
    {
        auto part = [&](FieldObject o)
        {
            o.p = {p.x + (o.p.x - p.x) * 3.75f, p.y + (o.p.y - p.y) * 3.75f};
            o.w *= 3.75f;
            o.d *= 3.75f;
            o.h *= 3.75f;
            Add(o);
        };
        if (!open)
        {
            part({p, FieldShape::Building, 4, 4, 2.7f + (v % 3) * 0.45f, v, true});
            return;
        }
        part({p, FieldShape::Floor, 5, 5, 0, v, false});
        // Continuous walls with a broad southern doorway; loose rubble never seals it.
        part({p, FieldShape::Wall, 5, 0.3f, 2.6f, v, true});
        part({{p.x, p.y + 0.3f}, FieldShape::Wall, 0.3f, 4.7f, 2.0f, v + 1, true});
        part({{p.x + 4.7f, p.y + 0.3f}, FieldShape::Wall, 0.3f, 4.7f, 1.3f, v + 2, true});
        part({{p.x, p.y + 4.7f}, FieldShape::Wall, 1.4f, 0.3f, 0.8f, v, true});
        part({{p.x + 3.6f, p.y + 4.7f}, FieldShape::Wall, 1.4f, 0.3f, 0.6f, v, true});
        lootSites.push_back({p.x + 9.375f, p.y + 9.375f});
    }

    // The parameter is retained for callers/tests; geography and population seed are fixed.
    void Generate(unsigned)
    {
        seed = 20261202;
        trailFinished = trailQuest = bridgeQuest = bridgeRepaired = false;
        bridgeBossDefeated = false;
        timber = rope = 0;
        rewards.fill(false);
        tiles.fill(WorldTerrain::Meadow);
        objects.clear();
        lootSites.clear();
        for (auto& bucket : buckets)
        {
            bucket.clear();
        }
        villages[0] = {{65, 55}, "솔그늘 마을", "북서쪽 숲에 둘러싸인 마을", 5, 5};
        villages[1] = {{125, 255}, "물버들 마을", "남쪽 강변의 마을", 5, 5};
        float exitLeft = 0;
        for (const auto& part : WildernessExitParts)
            exitLeft = (std::min)(exitLeft, part.x);
        regions = {{{30.0f - exitLeft, 120.0f},
                    {211.5f, 90.5f},
                    {300, 40},
                    {340, 40},
                    {380, 40},
                    {300, 280},
                    {340, 280},
                    {380, 280}}};
        logs = {{{110.5f, 60.5f}, {70.5f, 180.5f}}};
        auto paint = [&](int left, int top, int right, int bottom, WorldTerrain terrain)
        {
            for (int y = top; y <= bottom; ++y)
            {
                for (int x = left; x <= right; ++x)
                {
                    tiles[y * Width + x] = terrain;
                }
            }
        };
        paint(100, 24, 116, 74, WorldTerrain::Forest);
        paint(30, 90, 75, 106, WorldTerrain::Forest);
        paint(65, 150, 74, 209, WorldTerrain::Forest);
        paint(30, 264, 78, 276, WorldTerrain::Forest);
        paint(113, 24, 123, 80, WorldTerrain::Forest);
        paint(124, 69, 163, 80, WorldTerrain::Forest);
        paint(int(regions[0].x - 7), 119, 164, 121, WorldTerrain::Road);
        paint(175, 119, 199, 121, WorldTerrain::Road);
        paint(197, 89, 199, 120, WorldTerrain::Road);
        paint(198, 89, 214, 91, WorldTerrain::Road);
        paint(165, 0, 174, Height - 1, WorldTerrain::River);
        paint(30, 210, 164, 222, WorldTerrain::River);
        paint(40, 210, 48, 222, WorldTerrain::Bridge);
        paint(165, 117, 165, 123, WorldTerrain::Bridge);
        paint(174, 117, 174, 123, WorldTerrain::Bridge);

        // Keep quiet footpaths open without painting extra roads on the story map.
        const std::vector<std::pair<Vec2, Vec2>> paths = {{{90, 120}, {95, 120}},
                                                          {{95, 120}, {95, 55}},
                                                          {{95, 55}, {65, 55}},
                                                          {{95, 60}, {110.5f, 60.5f}},
                                                          {{90, 120}, {90, 180}},
                                                          {{90, 180}, {70.5f, 180.5f}},
                                                          {{90, 120}, {44, 120}},
                                                          {{44, 120}, {44, 294}},
                                                          {{44, 255}, {125, 255}},
                                                          {{44, 294}, {55, 294}}};
        auto nearPath = [&](Vec2 p)
        {
            for (const auto& path : paths)
            {
                Vec2 d{path.second.x - path.first.x, path.second.y - path.first.y};
                float length = d.x * d.x + d.y * d.y;
                float t = length > 0
                              ? ((p.x - path.first.x) * d.x + (p.y - path.first.y) * d.y) / length
                              : 0;
                t = (std::max)(0.0f, (std::min)(1.0f, t));
                if (Distance(p, {path.first.x + d.x * t, path.first.y + d.y * t}) < 3)
                {
                    return true;
                }
            }
            return false;
        };
        auto safeAdd = [&](FieldObject o)
        {
            if (o.shape == FieldShape::Building)
            {
                const auto& model = Architecture(NearVillage(o.p), o.variation);
                o.d = o.w * model.depthRatio;
                o.h = o.w * model.heightRatio;
            }
            if (!InPlayableArea(o.p) || !InPlayableArea({o.p.x + o.w, o.p.y + o.d}))
            {
                return false;
            }
            for (int y = int(o.p.y); y < int(std::ceil(o.p.y + o.d)); ++y)
            {
                for (int x = int(o.p.x); x < int(std::ceil(o.p.x + o.w)); ++x)
                {
                    if (At(x, y) == WorldTerrain::River || At(x, y) == WorldTerrain::Bridge)
                    {
                        return false;
                    }
                }
            }
            if (!DecorationClear(o))
            {
                return false;
            }
            Add(o);
            return true;
        };
        for (int i = 0; i < int(villages.size()); ++i)
        {
            Vec2 c = villages[i].center;
            for (int house = 0; house < 5; ++house)
            {
                static const Vec2 offsets[] = {{-13, -11}, {-4, -11}, {5, -11}, {-13, 5}, {5, 5}};
                Vec2 p{c.x + offsets[house].x, c.y + offsets[house].y};
                safeAdd({p,
                         FieldShape::Building,
                         7.0f,
                         7.0f,
                         2.8f + (house % 3) * 0.35f,
                         unsigned(i * 10 + house),
                         true});
            }
        }
        // Chapter 1 silhouette: a shelter, ruined buildings and a warehouse around the entrance.
        // The authored town lies behind the western boundary; its open road faces east.
        // Keep each wall/building separate for collision and painter ordering.
        for (unsigned i = 0; i < sizeof(WildernessExitParts) / sizeof(WildernessExitParts[0]); ++i)
        {
            const auto& part = WildernessExitParts[i];
            objects.push_back(
                {{regions[0].x + part.x, regions[0].y + part.y},
                 part.floor ? FieldShape::Chapter1ExitFloor : FieldShape::Chapter1Exit,
                 part.w,
                 part.d,
                 part.h,
                 i,
                 part.solid});
        }
        for (int i = 0; i < 9; ++i)
        {
            for (float x : {124.0f, 160.0f})
                Add({{x, 24.0f + i * 5}, FieldShape::Wall, 1, 5, 3.6f, 0, true});
            Add({{124.0f + i * 4, 68}, FieldShape::Wall, 4, 1, 3.6f, 0, true});
        }
        // The southern ruin's salvage interaction stays outside its facade.
        safeAdd({{49, 280}, FieldShape::Building, 12, 10, 7, 44, true});
        for (int y = 26; y < 299; y += 2)
        {
            for (int x = 32; x < 223; x += 2)
            {
                Vec2 p{x + 0.3f, y + 0.3f};
                unsigned v = unsigned(x * 73856093u) ^ unsigned(y * 19349663u);
                v ^= v >> 13;
                if (Enclosure(p, 1) || !InPlayableArea(p) || VillageAt(p) >= 0 || nearPath(p) ||
                    Distance(p, regions[0]) < 15 || Distance(p, regions[1]) < 10 ||
                    (x >= 47 && x <= 67 && y >= 278))
                {
                    continue;
                }
                auto terrain = At(x, y);
                if (terrain == WorldTerrain::Road || terrain == WorldTerrain::Bridge ||
                    terrain == WorldTerrain::River)
                {
                    continue;
                }
                unsigned roll = v % 100;
                if (roll < (terrain == WorldTerrain::Forest ? 86u : 6u))
                {
                    safeAdd({p,
                             v % 2 ? FieldShape::Pine : FieldShape::RoundTree,
                             0.65f,
                             0.65f,
                             4.2f + v % 5 * 0.15f,
                             v,
                             true});
                }
                else if (roll < 13)
                {
                    safeAdd({p, FieldShape::Boulder, 1.0f, 1.0f, 0.8f + v % 3 * 0.25f, v, true});
                }
                else if (roll > 96)
                {
                    if (safeAdd({p, FieldShape::Crates, 0.8f, 0.8f, 0.7f, v, true}))
                    {
                        lootSites.push_back({p.x + 1.4f, p.y + 0.4f});
                    }
                }
                else if (roll % 3 == 0)
                {
                    safeAdd({p,
                             v % 2 ? FieldShape::Grass : FieldShape::Rubble,
                             0.7f,
                             0.7f,
                             0.15f,
                             v,
                             false});
                }
            }
        }
        // Stable irregular offsets: move existing trees rather than adding/removing them.
        for (size_t i = 0; i < objects.size(); ++i)
        {
            auto& tree = objects[i];
            if (tree.shape != FieldShape::Pine && tree.shape != FieldShape::RoundTree)
            {
                continue;
            }
            Vec2 original = tree.p;
            unsigned hash = tree.variation ^ 0x9e3779b9u;
            for (int attempt = 0; attempt < 12; ++attempt)
            {
                hash = hash * 1664525u + 1013904223u;
                float dx = (float((hash >> 8) % 2001) / 1000 - 1) * 0.85f;
                hash = hash * 1664525u + 1013904223u;
                float dy = (float((hash >> 8) % 2001) / 1000 - 1) * 0.85f;
                FieldObject candidate = tree;
                candidate.p = {original.x + dx, original.y + dy};
                if (!InPlayableArea(candidate.p, 1) || nearPath(candidate.p) ||
                    VillageAt(candidate.p) >= 0 ||
                    At(int(candidate.p.x), int(candidate.p.y)) !=
                        At(int(original.x), int(original.y)) ||
                    !DecorationClear(candidate))
                {
                    continue;
                }
                bool clear = true;
                for (int y = int(std::floor(candidate.p.y - 0.5f)); y <= int(candidate.p.y + 1.2f);
                     ++y)
                {
                    for (int x = int(std::floor(candidate.p.x - 0.5f));
                         x <= int(candidate.p.x + 1.2f);
                         ++x)
                    {
                        auto terrain = At(x, y);
                        clear = clear && terrain != WorldTerrain::River &&
                                terrain != WorldTerrain::Bridge && terrain != WorldTerrain::Road;
                    }
                }
                for (size_t other = 0; clear && other < objects.size(); ++other)
                {
                    const auto& o = objects[other];
                    if (other != i && o.solid && candidate.p.x < o.p.x + o.w + 0.15f &&
                        candidate.p.x + candidate.w + 0.15f > o.p.x &&
                        candidate.p.y < o.p.y + o.d + 0.15f &&
                        candidate.p.y + candidate.d + 0.15f > o.p.y)
                    {
                        clear = false;
                    }
                }
                if (clear)
                {
                    tree.p = candidate.p;
                    break;
                }
            }
        }
        for (auto& bucket : buckets)
        {
            bucket.clear();
        }
        solids.assign(Columns * Rows, {});
        for (int i = 0; i < int(objects.size()); ++i)
        {
            const auto& o = objects[i];
            const auto p = o.p;
            if (o.solid)
                for (int y = int(p.y) / BucketSize; y <= int(p.y + o.d) / BucketSize && y < Rows;
                     ++y)
                    for (int x = int(p.x) / BucketSize;
                         x <= int(p.x + o.w) / BucketSize && x < Columns;
                         ++x)
                        solids[y * Columns + x].push_back(i);
            buckets[int(p.y) / BucketSize * Columns + int(p.x) / BucketSize].push_back(i);
        }
        lootSites.erase(std::remove_if(lootSites.begin(),
                                       lootSites.end(),
                                       [&](Vec2 p)
                                       {
                                           return !Walkable(p, 0.28f);
                                       }),
                        lootSites.end());
    }
};

inline WorldMap& SharedWorldMap()
{
    static WorldMap map;
    return map;
}

enum class JourneyEnding
{
    None,
    Happy,
    Bad
};

struct JourneyProgress
{
    bool axeOwned = false;
    bool axeEquipped = false, stoneEquipped = false, medicineEquipped = false;
    bool dashUnlocked = false;
    bool attackUnlocked = false;
    unsigned visited = 0;
    unsigned completed = 0;
    unsigned mapPieces = 0;
    int activeRegion = 0; // 0: wilderness; 1..8: chapter region.
    JourneyEnding ending = JourneyEnding::None;

    bool Visited(int chapter) const
    {
        return chapter >= 1 && chapter <= 8 && (visited & (1u << (chapter - 1)));
    }

    bool Completed(int chapter) const
    {
        return chapter >= 1 && chapter <= 8 && (completed & (1u << (chapter - 1)));
    }

    void Enter(int chapter)
    {
        if (chapter < 1 || chapter > 8)
        {
            return;
        }
        visited |= 1u << (chapter - 1);
        activeRegion = chapter;
    }

    // Call only from an authored story's actual completion event, never from entry/menu selection.
    void Complete(int chapter)
    {
        if (activeRegion != chapter || !Visited(chapter))
        {
            return;
        }
        completed |= 1u << (chapter - 1);
        mapPieces |= 1u << (chapter - 1);
        if (chapter == 8)
        {
            ending = (completed & 0x7fu) == 0x7fu ? JourneyEnding::Happy : JourneyEnding::Bad;
        }
    }

    bool CanLeave() const
    {
        return activeRegion == 0 || Completed(activeRegion);
    }
};

inline JourneyProgress& Journey()
{
    static JourneyProgress progress;
    return progress;
}
