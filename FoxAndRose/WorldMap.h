#pragma once
#include "Renderer.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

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
    Crates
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
constexpr bool DebugChapterBookmarks = true;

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
    static constexpr int Width = 320;
    static constexpr int Height = 224;
    static constexpr int BucketSize = 8;
    static constexpr int Columns = Width / BucketSize;
    static constexpr int Rows = Height / BucketSize;
    std::array<WorldTerrain, Width * Height> tiles{};
    std::array<Vec2, 8> regions{};
    std::vector<FieldObject> objects;
    std::array<std::vector<int>, Columns * Rows> buckets;
    std::vector<Vec2> lootSites;
    unsigned seed = 0;

    WorldMap()
    {
        Generate(std::random_device{}());
    }

    static float Distance(Vec2 a, Vec2 b)
    {
        float x = a.x - b.x, y = a.y - b.y;
        return std::sqrt(x * x + y * y);
    }

    WorldTerrain At(int x, int y) const
    {
        if (x < 0 || y < 0 || x >= Width || y >= Height)
            return WorldTerrain::River;
        return tiles[y * Width + x];
    }

    bool Walkable(Vec2 p, float radius = 0) const
    {
        if (p.x < 1 + radius || p.y < 1 + radius || p.x >= Width - 1 - radius ||
            p.y >= Height - 1 - radius)
            return false;
        for (int y = int(p.y - radius); y <= int(p.y + radius); ++y)
            for (int x = int(p.x - radius); x <= int(p.x + radius); ++x)
                if (At(x, y) == WorldTerrain::River)
                    return false;
        // The largest scaled building extends 21 units from its bucket origin.
        int left = (std::max)(0, int(p.x - radius - 21) / BucketSize);
        int right = (std::min)(Columns - 1, int(p.x + radius) / BucketSize);
        int top = (std::max)(0, int(p.y - radius - 21) / BucketSize);
        int bottom = (std::min)(Rows - 1, int(p.y + radius) / BucketSize);
        for (int y = top; y <= bottom; ++y)
            for (int x = left; x <= right; ++x)
                for (int id : buckets[y * Columns + x])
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
        for (size_t i = 0; i < regions.size(); ++i)
        {
            Vec2 p = regions[i];
            float radius = i == 0 ? 29.0f : 10.0f;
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
            o.p = {p.x + (o.p.x - p.x) * 3, p.y + (o.p.y - p.y) * 3};
            o.w *= 3;
            o.d *= 3;
            o.h *= 3;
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
        lootSites.push_back({p.x + 7.5f, p.y + 7.5f});
    }

    void Generate(unsigned value)
    {
        seed = value;
        std::mt19937 random(seed);
        auto jitter = [&]()
        {
            return int(random() % 9) - 4;
        };
        tiles.fill(WorldTerrain::Meadow);
        objects.clear();
        lootSites.clear();
        for (auto& bucket : buckets)
            bucket.clear();
        regions = {{{31.5f, 33.5f},
                    {107.5f, 37.5f},
                    {199.5f, 39.5f},
                    {281.5f, 55.5f},
                    {265.5f, 175.5f},
                    {177.5f, 171.5f},
                    {87.5f, 175.5f},
                    {59.5f, 73.5f}}};
        for (auto& p : regions)
        {
            p.x += jitter();
            p.y += jitter();
        }
        for (int row = 0; row < 10; ++row)
            for (int col = 0; col < 16; ++col)
            {
                Vec2 center{col * 19.0f + 10 + jitter(), row * 21.0f + 10 + jitter()};
                WorldTerrain kind = (col + row * 3) % 5 == 0 ? WorldTerrain::Ruin
                                                             : (random() % 2 ? WorldTerrain::Forest
                                                                             : WorldTerrain::Rock);
                float radius = 7.0f + random() % 7;
                for (int y = (std::max)(1, int(center.y - radius));
                     y < (std::min)(Height - 1, int(center.y + radius));
                     ++y)
                    for (int x = (std::max)(1, int(center.x - radius));
                         x < (std::min)(Width - 1, int(center.x + radius));
                         ++x)
                        if (Distance({x + 0.5f, y + 0.5f}, center) < radius)
                            tiles[y * Width + x] = kind;
            }
        float phase = (random() % 628) * 0.01f;
        for (int y = 1; y < Height - 1; ++y)
        {
            int riverX = int(150 + 16 * std::sin(y * 0.032f + phase));
            for (int x = riverX - 3; x <= riverX + 3; ++x)
                tiles[y * Width + x] = WorldTerrain::River;
        }
        auto road = [&](int x, int y)
        {
            if (x <= 0 || y <= 0 || x >= Width - 1 || y >= Height - 1)
                return;
            auto& t = tiles[y * Width + x];
            t = t == WorldTerrain::River ? WorldTerrain::Bridge : WorldTerrain::Road;
        };
        for (int x = 2; x < Width - 2; ++x)
            for (int dy = -1; dy <= 1; ++dy)
                road(x, Height / 2 + dy);
        for (Vec2 p : regions)
        {
            int x = int(p.x), y = int(p.y);
            for (int yy = (std::min)(y, Height / 2); yy <= (std::max)(y, Height / 2); ++yy)
                for (int dx = -1; dx <= 1; ++dx)
                    road(x + dx, yy);
            for (int dy = -3; dy <= 3; ++dy)
                for (int dx = -3; dx <= 3; ++dx)
                    road(x + dx, y + dy);
        }
        // Buildings occupy separate lots; their door approaches remain free.
        std::vector<Vec2> lots;
        for (int y = 4; y < Height - 23; y += 22)
            for (int x = 4; x < Width - 23; x += 22)
            {
                bool ruin = At(x + 2, y + 2) == WorldTerrain::Ruin;
                if (Reserved(float(x), float(y), 18, 21) ||
                    (ruin ? random() % 5 == 0 : random() % 24 != 0))
                    continue;
                lots.push_back({float(x), float(y)});
                Building(lots.back(), random() % 3 != 0, random());
            }
        for (int y = 2; y < Height - 2; y += 2)
            for (int x = 2; x < Width - 2; x += 2)
            {
                Vec2 p{x + 0.15f + (random() % 40) * 0.01f, y + 0.15f + (random() % 40) * 0.01f};
                if (Reserved(p.x, p.y))
                    continue;
                bool inLot = false;
                for (Vec2 lot : lots)
                    if (p.x > lot.x - 1 && p.x < lot.x + 19 && p.y > lot.y - 1 && p.y < lot.y + 22)
                    {
                        inLot = true;
                        break;
                    }
                if (inLot)
                    continue;
                auto t = At(x, y);
                unsigned roll = random() % 100, v = random();
                int trees = t == WorldTerrain::Forest ? 72 : 12;
                int rocks = t == WorldTerrain::Rock ? 55 : 8;
                if (roll < unsigned(trees))
                    Add({p,
                         v % 2 ? FieldShape::Pine : FieldShape::RoundTree,
                         0.5f,
                         0.5f,
                         3.3f + (v % 8) * 0.1f,
                         v,
                         true});
                else if (roll < unsigned(trees + rocks))
                    Add({p, FieldShape::Boulder, 0.9f, 0.9f, 0.7f + (v % 4) * 0.25f, v, true});
                else if (roll > 94)
                {
                    Add({p, FieldShape::Crates, 0.8f, 0.8f, 0.6f, v, true});
                    lootSites.push_back({p.x + 1.1f, p.y + 0.4f});
                }
                else
                    Add({p,
                         v % 3 ? FieldShape::Grass : FieldShape::Rubble,
                         0.7f,
                         0.7f,
                         0.15f,
                         v,
                         false});
            }
        // A small, recognizable southern shelter, northern pen and eastern warehouse.
        Vec2 home = regions[0];
        auto homePart = [&](FieldObject o)
        {
            if (o.shape != FieldShape::Crates)
            {
                o.w *= 3;
                o.d *= 3;
                o.h *= 3;
            }
            o.p = {home.x + (o.p.x - home.x) * 3, home.y + (o.p.y - home.y) * 3};
            Add(o);
        };
        homePart({{home.x - 7, home.y - 7}, FieldShape::Building, 2.5f, 3, 2.5f, 1, true});
        homePart({{home.x - 2, home.y - 8}, FieldShape::Building, 2.5f, 3, 3.4f, 2, true});
        homePart({{home.x + 5, home.y - 8}, FieldShape::Building, 3, 7, 2.8f, 3, true});
        homePart({{home.x - 7, home.y + 2}, FieldShape::Wall, 5, 0.3f, 1.3f, 4, true});
        homePart({{home.x - 7, home.y + 2}, FieldShape::Wall, 0.3f, 4, 1.3f, 5, true});
        homePart({{home.x - 7, home.y + 6}, FieldShape::Wall, 5, 0.3f, 0.7f, 6, true});
        homePart({{home.x - 6, home.y + 4}, FieldShape::Crates, 0.8f, 0.8f, 0.8f, 7, true});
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
