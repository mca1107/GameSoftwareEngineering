#pragma once
#include "WorldMap.h"
#include "InventoryPanel.h"
#ifdef FAR_ACTOR_SCENE
#include "SceneGraph.h"
#endif

class Wilderness
{
public:
    Vec2 position;
    int region = 0;
    float time = 0;
    int facing = 0;
    bool moving = false;

    Wilderness() : position(SharedWorldMap().regions[0])
    {
        position.y += 2.5f;
#ifdef FAR_ACTOR_SCENE
        m_Scene.Root()
            .CreateChild<Actor>("FieldTerrain")
            .SetDraw(ActorLayer::Ground,
                     [this](const Actor&, Renderer& r)
                     {
                         DrawTerrain(r);
                     });
        const auto& map = SharedWorldMap();
        for (int y = 1; y < WorldMap::Height - 1; ++y)
        {
            for (int x = 1; x < WorldMap::Width - 1; ++x)
            {
                auto kind = map.At(x, y);
                if (HasObject(x, y, kind))
                {
                    auto& actor =
                        m_Scene.Root().CreateChild<Actor>("FieldScenery", Vec2{x + 0.5f, y + 0.5f});
                    actor.SetDraw(ActorLayer::World,
                                  [this, kind](const Actor& a, Renderer& r)
                                  {
                                      DrawObject(r, a.WorldPosition(), kind);
                                  });
                }
            }
        }
        for (int i = 0; i < 8; ++i)
        {
            auto& actor = m_Scene.Root().CreateChild<Actor>("RegionEntrance", map.regions[i]);
            actor.SetDraw(ActorLayer::World,
                          [this, i](const Actor&, Renderer& r)
                          {
                              DrawEntrance(r, i);
                          });
        }
        m_Fox = &m_Scene.Root().CreateChild<Actor>("FieldFox", position);
        m_Fox->SetDraw(ActorLayer::World,
                       [this](const Actor&, Renderer& r)
                       {
                           DrawFox(r);
                       });
        m_Scene.Root()
            .CreateChild<Actor>("FieldHud")
            .SetDraw(ActorLayer::Hud,
                     [this](const Actor&, Renderer& r)
                     {
                         DrawHud(r);
                     });
        m_RegionScene.Root()
            .CreateChild<Actor>("RegionTerrain")
            .SetDraw(ActorLayer::Ground,
                     [this](const Actor&, Renderer& r)
                     {
                         DrawRegionTerrain(r);
                     });
        m_RegionFox = &m_RegionScene.Root().CreateChild<Actor>("RegionFox", m_RegionPosition);
        m_RegionFox->SetDraw(ActorLayer::World,
                             [this](const Actor&, Renderer& r)
                             {
                                 DrawRegionFox(r);
                             });
        m_RegionScene.Root()
            .CreateChild<Actor>("RegionHud")
            .SetDraw(ActorLayer::Hud,
                     [this](const Actor&, Renderer& r)
                     {
                         DrawRegionHud(r);
                     });
#endif
    }

    InventoryStatus Status() const
    {
        InventoryStatus status;
        status.mapPieces = Journey().mapPieces;
        status.showSampleEffect = false;
        return status;
    }

    void Update(float dt, const bool* keys)
    {
        if (Journey().ending != JourneyEnding::None)
        {
            return;
        }
        dt = (std::min)(dt, 0.05f);
        time += dt;
        float x = (keys['d'] ? 1.0f : 0) - (keys['a'] ? 1.0f : 0);
        float y = (keys['s'] ? 1.0f : 0) - (keys['w'] ? 1.0f : 0);
        moving = x != 0 || y != 0;
        if (!moving)
        {
            return;
        }
        facing = x < 0 ? 1 : x > 0 ? 2 : y < 0 ? 3 : 0;
        Vec2 delta{(x + y) * 0.7071f * 7 * dt, (y - x) * 0.7071f * 7 * dt};
        Vec2& p = region ? m_RegionPosition : position;
        auto valid = [&](Vec2 at)
        {
            if (region)
            {
                return at.x >= 1 && at.y >= 1 && at.x <= 15 && at.y <= 15;
            }
            for (Vec2 offset :
                 {Vec2{-0.2f, -0.2f}, Vec2{0.2f, -0.2f}, Vec2{-0.2f, 0.2f}, Vec2{0.2f, 0.2f}})
            {
                if (!SharedWorldMap().Walkable({at.x + offset.x, at.y + offset.y}))
                {
                    return false;
                }
            }
            return true;
        };
        if (valid({p.x + delta.x, p.y}))
        {
            p.x += delta.x;
        }
        if (valid({p.x, p.y + delta.y}))
        {
            p.y += delta.y;
        }
    }

    int NearbyRegion() const
    {
        if (region)
        {
            return -1;
        }
        const auto& locations = SharedWorldMap().regions;
        for (int i = 0; i < 8; ++i)
        {
            if (WorldMap::Distance(position, locations[i]) < 2.4f)
            {
                return i + 1;
            }
        }
        return -1;
    }

    void EnterRegion(int chapter)
    {
        region = chapter;
        m_RegionPosition = {8, 12};
    }

    void ReturnToField(int chapter)
    {
        region = 0;
        position = SharedWorldMap().regions[chapter - 1];
        position.y += 2.5f;
    }

    void Draw(Renderer& r, int width, int height)
    {
        m_Width = width;
        m_Height = height;
        m_Scale = 28 * (std::min)(1.4f, height / 800.0f);
        if (region)
        {
#ifdef FAR_ACTOR_SCENE
            m_RegionFox->SetWorldPosition(m_RegionPosition);
            r.DrawScene(m_RegionScene,
                        {m_RegionPosition, width, height, m_Scale},
                        time,
                        SceneOrdering::Depth);
#else
            DrawRegion(r);
#endif
            return;
        }
#ifdef FAR_ACTOR_SCENE
        m_Fox->SetWorldPosition(position);
        r.DrawScene(m_Scene, {position, width, height, m_Scale}, time, SceneOrdering::Depth);
#else
        r.Begin(time);
        DrawTerrain(r);

        struct Item
        {
            Vec2 p;
            WorldTerrain kind;
            int chapter;
        };

        std::vector<Item> items;
        const auto& map = SharedWorldMap();
        for (int y = 1; y < WorldMap::Height - 1; ++y)
        {
            for (int x = 1; x < WorldMap::Width - 1; ++x)
            {
                Vec2 p{x + 0.5f, y + 0.5f};
                if (Visible(p) && HasObject(x, y, map.At(x, y)))
                {
                    items.push_back({p, map.At(x, y), -1});
                }
            }
        }
        for (int i = 0; i < 8; ++i)
        {
            if (Visible(map.regions[i]))
            {
                items.push_back({map.regions[i], WorldTerrain::Road, i});
            }
        }
        items.push_back({position, WorldTerrain::Meadow, -2});
        std::stable_sort(items.begin(),
                         items.end(),
                         [](const Item& a, const Item& b)
                         {
                             return a.p.x + a.p.y < b.p.x + b.p.y;
                         });
        for (const auto& item : items)
        {
            if (item.chapter == -2)
            {
                DrawFox(r);
            }
            else if (item.chapter >= 0)
            {
                DrawEntrance(r, item.chapter);
            }
            else
            {
                DrawObject(r, item.p, item.kind);
            }
        }
        r.FinishWorld(time);
        DrawHud(r);
        r.Flush();
#endif
    }

private:
    int m_Width = 1280, m_Height = 800;
    float m_Scale = 28;
    Vec2 m_RegionPosition{8, 12};
#ifdef FAR_ACTOR_SCENE
    SceneGraph m_Scene, m_RegionScene;
    Actor* m_Fox = nullptr;
    Actor* m_RegionFox = nullptr;
#endif
    static bool HasObject(int x, int y, WorldTerrain kind)
    {
        return (kind == WorldTerrain::Forest && (x * 7 + y * 11) % 9 == 0) ||
               ((kind == WorldTerrain::Rock || kind == WorldTerrain::Ruin) && x % 2 == 0 &&
                y % 2 == 0);
    }

    Vec2 Project(Vec2 p) const
    {
        Vec2 camera = region ? m_RegionPosition : position;
        float x = p.x - camera.x, y = p.y - camera.y;
        return {m_Width * 0.5f + (x - y) * m_Scale, m_Height * 0.53f + (x + y) * m_Scale * 0.5f};
    }

    bool Visible(Vec2 p) const
    {
        Vec2 s = Project(p);
        return s.x > -120 && s.x < m_Width + 120 && s.y > -80 && s.y < m_Height + 160;
    }

    void Tile(Renderer& r, int x, int y, Color color, int material = 0)
    {
        r.Surface(Project({float(x), float(y)}),
                  Project({x + 1.0f, float(y)}),
                  Project({x + 1.0f, y + 1.0f}),
                  Project({float(x), y + 1.0f}),
                  color,
                  material,
                  1,
                  1);
    }

    void DrawTerrain(Renderer& r)
    {
        const auto& map = SharedWorldMap();
        for (int y = 0; y < WorldMap::Height; ++y)
        {
            for (int x = 0; x < WorldMap::Width; ++x)
            {
                if (!Visible({float(x), float(y)}))
                {
                    continue;
                }
                Color color = WorldMap::Tint(map.At(x, y));
                float variation = ((x * 17 + y * 31) % 7) * 0.008f;
                color.r += variation;
                color.g += variation;
                Tile(r, x, y, color, map.At(x, y) == WorldTerrain::River ? 7 : 0);
            }
        }
    }

    void DrawObject(Renderer& r, Vec2 p, WorldTerrain kind)
    {
        Vec2 s = Project(p);
        float scale = m_Scale / 28;
        if (kind == WorldTerrain::Forest)
        {
            r.Line(s, {s.x, s.y - 45 * scale}, 5 * scale, {0.27f, 0.22f, 0.15f});
            r.Ellipse({s.x, s.y - 45 * scale}, 19 * scale, 27 * scale, {0.18f, 0.30f, 0.20f});
            r.Ellipse(
                {s.x - 5 * scale, s.y - 54 * scale}, 13 * scale, 18 * scale, {0.29f, 0.40f, 0.24f});
        }
        else
        {
            r.DrawModel(kind == WorldTerrain::Ruin ? Renderer::Model::Wall : Renderer::Model::Stone,
                        s,
                        scale);
        }
    }

    void DrawEntrance(Renderer& r, int i)
    {
        Vec2 s = Project(SharedWorldMap().regions[i]);
        r.Ellipse(s, 35, 17, {0.87f, 0.70f, 0.30f, 0.45f});
        r.Line({s.x - 22, s.y}, {s.x - 22, s.y - 42}, 6, {0.48f, 0.44f, 0.32f});
        r.Line({s.x + 22, s.y}, {s.x + 22, s.y - 42}, 6, {0.48f, 0.44f, 0.32f});
        r.Line({s.x - 22, s.y - 42}, {s.x + 22, s.y - 42}, 7, {0.57f, 0.49f, 0.34f});
        r.Text(s.x, s.y - 64, L"지역 " + std::to_wstring(i + 1), {0.94f, 0.88f, 0.67f}, 0.7f, true);
        if (NearbyRegion() == i + 1)
        {
            r.Text(s.x, s.y - 90, L"F", {1, 1, 1}, 0.9f, true);
        }
    }

    void DrawFox(Renderer& r)
    {
        r.Character(Project(position),
                    m_Scale / 28 * 0.76f,
                    facing,
                    moving ? 1 + int(time * 9) % 7 : 0,
                    false);
    }

    void DrawHud(Renderer& r)
    {
        r.Rect(14, 14, 230, 190, {0.06f, 0.10f, 0.09f, 0.92f});
        r.Text(28, 25, L"야생 지대", {0.92f, 0.85f, 0.63f}, 0.85f);
        auto mini = [&](Vec2 p)
        {
            return Vec2{129 + (p.x / 160 - p.y / 112) * 104, 65 + (p.x / 160 + p.y / 112) * 61};
        };
        const auto& map = SharedWorldMap();
        for (int y = 0; y < WorldMap::Height; y += 4)
        {
            for (int x = 0; x < WorldMap::Width; x += 4)
            {
                r.Quad(mini({float(x), float(y)}),
                       mini({x + 4.0f, float(y)}),
                       mini({x + 4.0f, y + 4.0f}),
                       mini({float(x), y + 4.0f}),
                       WorldMap::Tint(map.At(x, y)));
            }
        }
        for (int i = 0; i < 8; ++i)
        {
            r.Ellipse(mini(map.regions[i]), 3, 2, {0.97f, 0.76f, 0.31f});
        }
        r.Ellipse(mini(position), 3, 3, {1, 1, 1});
        r.Text(28,
               m_Height - 34,
               L"WASD 이동  ·  F 지역 입장  ·  E 인벤토리",
               {0.93f, 0.88f, 0.7f},
               0.75f);
    }

    void DrawRegionTerrain(Renderer& r)
    {
        for (int y = 0; y < 17; ++y)
        {
            for (int x = 0; x < 17; ++x)
            {
                Tile(r, x, y, {0.34f, 0.39f, 0.28f});
            }
        }
    }

    void DrawRegionFox(Renderer& r)
    {
        r.Character(
            Project(m_RegionPosition), 0.76f, facing, moving ? 1 + int(time * 9) % 7 : 0, false);
    }

    void DrawRegionHud(Renderer& r)
    {
        r.Text(m_Width * 0.5f,
               40,
               L"챕터 " + std::to_wstring(region),
               {0.95f, 0.86f, 0.65f},
               1.1f,
               true);
        r.Text(m_Width * 0.5f,
               80,
               L"이 지역의 이야기는 아직 준비 중입니다.",
               {0.9f, 0.9f, 0.8f},
               0.85f,
               true);
        r.Text(m_Width * 0.5f,
               112,
               L"스토리를 완료하기 전에는 야생 지대로 나갈 수 없습니다.",
               {0.8f, 0.83f, 0.75f},
               0.75f,
               true);
        if (Journey().ending != JourneyEnding::None)
        {
            bool happy = Journey().ending == JourneyEnding::Happy;
            r.Rect(0, 0, float(m_Width), float(m_Height), {0.025f, 0.04f, 0.035f, 0.96f});
            r.Text(m_Width * 0.5f,
                   m_Height * 0.4f,
                   happy ? L"다시, 장미에게로" : L"돌아가지 않은 여우",
                   {0.94f, 0.82f, 0.59f},
                   1.4f,
                   true);
            r.Text(m_Width * 0.5f,
                   m_Height * 0.5f,
                   happy ? L"함께 쌓은 시간의 소중함을 깨달은 여우는 장미에게 돌아가 화해했다."
                         : L"허전함의 이유를 깨닫지 못한 여우는 장미에게 돌아가지 않았다.",
                   {0.85f, 0.86f, 0.77f},
                   0.8f,
                   true);
        }
    }

    void DrawRegion(Renderer& r)
    {
        r.Begin(time);
        DrawRegionTerrain(r);
        DrawRegionFox(r);
        r.FinishWorld(time);
        DrawRegionHud(r);
        r.Flush();
    }
};
