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

struct WorldMap
{
    static constexpr int Width = 160;
    static constexpr int Height = 112;
    std::array<WorldTerrain, Width * Height> tiles{};
    std::array<Vec2, 8> regions{};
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
        {
            return WorldTerrain::Rock;
        }
        return tiles[y * Width + x];
    }

    bool Walkable(Vec2 p) const
    {
        if (p.x < 1 || p.y < 1 || p.x >= Width - 1 || p.y >= Height - 1)
        {
            return false;
        }
        auto t = At(static_cast<int>(p.x), static_cast<int>(p.y));
        return t != WorldTerrain::River && t != WorldTerrain::Rock && t != WorldTerrain::Ruin;
    }

    static Color Tint(WorldTerrain t)
    {
        switch (t)
        {
        case WorldTerrain::Forest:
            return {0.22f, 0.34f, 0.23f};
        case WorldTerrain::Rock:
            return {0.43f, 0.45f, 0.42f};
        case WorldTerrain::River:
            return {0.24f, 0.45f, 0.51f};
        case WorldTerrain::Ruin:
            return {0.46f, 0.40f, 0.32f};
        case WorldTerrain::Road:
            return {0.59f, 0.52f, 0.36f};
        case WorldTerrain::Bridge:
            return {0.54f, 0.40f, 0.26f};
        default:
            return {0.37f, 0.43f, 0.28f};
        }
    }

    void Generate(unsigned value)
    {
        seed = value;
        std::mt19937 random(seed);
        auto jitter = [&]()
        {
            return static_cast<int>(random() % 9) - 4;
        };
        tiles.fill(WorldTerrain::Meadow);
        regions = {{{15.5f, 16.5f},
                    {53.5f, 18.5f},
                    {99.5f, 19.5f},
                    {140.5f, 27.5f},
                    {132.5f, 87.5f},
                    {88.5f, 85.5f},
                    {43.5f, 87.5f},
                    {29.5f, 36.5f}}};
        for (auto& p : regions)
        {
            p.x += jitter();
            p.y += jitter();
        }
        // Stratified placement spreads features across the entire field.
        for (int row = 0; row < 5; ++row)
        {
            for (int col = 0; col < 8; ++col)
            {
                Vec2 center{col * 19.0f + 10 + jitter(), row * 21.0f + 10 + jitter()};
                WorldTerrain kind = static_cast<WorldTerrain>(1 + random() % 2);
                if ((col + row * 3) % 5 == 0)
                {
                    kind = WorldTerrain::Ruin;
                }
                float radius = kind == WorldTerrain::Ruin ? 3.0f : 5.0f + random() % 4;
                for (int y = 1; y < Height - 1; ++y)
                {
                    for (int x = 1; x < Width - 1; ++x)
                    {
                        if (Distance({x + 0.5f, y + 0.5f}, center) < radius)
                        {
                            tiles[y * Width + x] = kind;
                        }
                    }
                }
            }
        }
        float phase = (random() % 628) * 0.01f;
        for (int y = 1; y < Height - 1; ++y)
        {
            int riverX = static_cast<int>(75 + 9 * std::sin(y * 0.055f + phase));
            for (int x = riverX - 2; x <= riverX + 2; ++x)
            {
                tiles[y * Width + x] = WorldTerrain::River;
            }
        }
        auto road = [&](int x, int y)
        {
            if (x <= 0 || y <= 0 || x >= Width - 1 || y >= Height - 1)
            {
                return;
            }
            auto& tile = tiles[y * Width + x];
            tile = tile == WorldTerrain::River ? WorldTerrain::Bridge : WorldTerrain::Road;
        };
        // A three-tile-wide connected road spine guarantees access to every entrance.
        for (int x = 2; x < Width - 2; ++x)
        {
            for (int dy = -1; dy <= 1; ++dy)
            {
                road(x, Height / 2 + dy);
            }
        }
        for (Vec2 p : regions)
        {
            int x = static_cast<int>(p.x), y = static_cast<int>(p.y);
            for (int yy = (std::min)(y, Height / 2); yy <= (std::max)(y, Height / 2); ++yy)
            {
                for (int dx = -1; dx <= 1; ++dx)
                {
                    road(x + dx, yy);
                }
            }
            for (int dy = -3; dy <= 3; ++dy)
            {
                for (int dx = -3; dx <= 3; ++dx)
                {
                    road(x + dx, y + dy);
                }
            }
        }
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
