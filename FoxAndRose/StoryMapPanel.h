#pragma once
#include "Renderer.h"
#include "WorldMap.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

inline int StoryMapCount(unsigned pieces)
{
    int count = 0;
    for (int i = 0; i < 8; ++i)
    {
        count += (pieces >> i) & 1u;
    }
    return count;
}

inline const wchar_t* StoryMapName(unsigned pieces)
{
    int count = StoryMapCount(pieces);
    return count == 8 ? L"지도" : count > 1 ? L"지도 조각들" : L"지도 조각";
}

// Shared torn edges form eight contiguous pieces. No unrecovered route is drawn.
inline std::vector<Vec2> StoryMapPolygon(int piece)
{
    static const int cells[] = {0, 4, 5, 7, 6, 3, 2, 1};
    int column = cells[piece] % 4, row = cells[piece] / 4;
    auto vertex = [](int x, int y)
    {
        float px = x / 16.0f, py = y / 8.0f;
        if (x > 0 && x < 16 && x % 4 == 0 && y % 4 != 0)
        {
            px += (y % 2 ? 0.012f : -0.014f);
        }
        if (y == 4 && x % 4 != 0)
        {
            py += (x % 2 ? 0.022f : -0.025f);
        }
        return Vec2{px, py};
    };
    std::vector<Vec2> polygon;
    for (int i = 0; i < 4; ++i)
    {
        polygon.push_back(vertex(column * 4 + i, row * 4));
    }
    for (int i = 0; i < 4; ++i)
    {
        polygon.push_back(vertex(column * 4 + 4, row * 4 + i));
    }
    for (int i = 0; i < 4; ++i)
    {
        polygon.push_back(vertex(column * 4 + 4 - i, row * 4 + 4));
    }
    for (int i = 0; i < 4; ++i)
    {
        polygon.push_back(vertex(column * 4, row * 4 + 4 - i));
    }
    return polygon;
}

inline bool StoryMapContains(const std::vector<Vec2>& polygon, Vec2 p)
{
    bool inside = false;
    for (size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++)
    {
        Vec2 a = polygon[i], b = polygon[j];
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x)
        {
            inside = !inside;
        }
    }
    return inside;
}

inline void DrawStoryMapFragment(
    Renderer& r, int piece, float x, float y, float w, float h, bool selected = false)
{
    auto polygon = StoryMapPolygon(piece);
    auto project = [&](Vec2 p)
    {
        return Vec2{x + p.x * w, y + p.y * h};
    };
    Vec2 center{};
    for (Vec2 p : polygon)
    {
        center.x += p.x / polygon.size();
        center.y += p.y / polygon.size();
    }
    Color paper = selected ? Color(0.9f, 0.82f, 0.62f) : Color(0.77f, 0.71f, 0.54f);
    for (size_t i = 0; i < polygon.size(); ++i)
    {
        r.Triangle(project(center),
                   project(polygon[i]),
                   project(polygon[(i + 1) % polygon.size()]),
                   paper);
    }
    std::vector<Vec2> screenPolygon;
    for (Vec2 p : polygon)
        screenPolygon.push_back(project(p));
    r.SetPolygonClip(screenPolygon);
    const auto& map = SharedWorldMap();
    if (piece == 0)
    {
        // Use the same world transform for terrain, buildings and the ink details.
        auto at = [&](float wx, float wy)
        {
            return project({(wx - 20) / 700, (wy - 6) / 630});
        };
        float s = (std::min)(w / 700, h / 630);
        for (int yy = 24; yy < 300; ++yy)
        {
            for (int xx = 30; xx < 175;)
            {
                const auto tile = map.At(xx, yy);
                int end = xx + 1;
                while (end < 175 && map.At(end, yy) == tile)
                    ++end;
                if (tile != WorldTerrain::Meadow)
                {
                    Color c = tile == WorldTerrain::River    ? Color(0.23f, 0.49f, 0.58f, 0.76f)
                              : tile == WorldTerrain::Bridge ? Color(0.34f, 0.19f, 0.09f)
                              : tile == WorldTerrain::Road   ? Color(0.65f, 0.39f, 0.17f)
                                                             : Color(0.34f, 0.49f, 0.23f, 0.22f);
                    Vec2 a = at(float(xx), float(yy)), b = at(float(end), float(yy + 1));
                    r.Rect(a.x, a.y, b.x - a.x, b.y - a.y + 0.1f, c);
                }
                xx = end;
            }
        }
        auto house = [&](Vec2 p, float size, Color roof)
        {
            r.Rect(p.x - size, p.y - size, 2 * size, 1.6f * size, {0.94f, 0.79f, 0.53f});
            r.Triangle({p.x - 1.3f * size, p.y - size},
                       {p.x, p.y - 2.1f * size},
                       {p.x + 1.3f * size, p.y - size},
                       roof);
            r.Rect(p.x - 0.3f * size,
                   p.y - 0.3f * size,
                   0.6f * size,
                   0.9f * size,
                   {0.30f, 0.21f, 0.13f});
        };
        for (const auto& o : map.objects)
        {
            if (o.p.x >= 165)
                continue;
            Vec2 p = at(o.p.x, o.p.y);
            if (o.shape == FieldShape::Wall || (o.shape == FieldShape::Chapter1Exit && o.solid))
                r.Rect(p.x,
                       p.y,
                       (std::max)(1.0f, o.w * w / 700),
                       (std::max)(1.0f, o.d * h / 630),
                       {0.33f, 0.34f, 0.30f});
            else if (o.shape == FieldShape::Building)
            {
                Vec2 center = at(o.p.x + o.w / 2, o.p.y + o.d / 2);
                if (map.NearVillage(o.p))
                    house(center, 4 * s, {0.58f, 0.24f, 0.13f});
                else
                {
                    r.Rect(p.x, p.y, 11 * s, 7 * s, {0.44f, 0.39f, 0.32f});
                    r.Rect(p.x, p.y - 4 * s, 4 * s, 6 * s, {0.36f, 0.32f, 0.28f});
                    r.Rect(p.x + 6 * s, p.y + 2 * s, 3 * s, 5 * s, paper);
                }
            }
            else if (o.shape == FieldShape::Boulder)
                r.Ellipse(p, 1.7f * s, s, {0.39f, 0.39f, 0.34f, 0.7f});
            else if ((o.shape == FieldShape::Pine || o.shape == FieldShape::RoundTree) &&
                     o.variation % 4 == 0)
            {
                Color leaf{0.16f, 0.36f + 0.03f * (o.variation % 5), 0.19f, 0.72f};
                if (o.shape == FieldShape::Pine)
                    r.Triangle(
                        {p.x - 2 * s, p.y + s}, {p.x, p.y - 4 * s}, {p.x + 2 * s, p.y + s}, leaf);
                else
                    r.Ellipse(p, 2 * s, 2 * s, leaf);
            }
        }
        house(at(map.regions[0].x - 5, 120), 6 * s, {0.29f, 0.38f, 0.32f});
    }
    r.SetPolygonClip();
}

// Captions are a final layer, after every recovered piece and its illustration.
inline void DrawStoryMapCaption(Renderer& r, float x, float y, float w, float h)
{
    float tx = x + w * (142.5f - 20) / 700;
    float ty = y + h * (46 - 6) / 630 - 7;
    float size = (std::min)(0.7f, w / 1800);
    for (Vec2 offset : {Vec2{-1, 0}, Vec2{1, 0}, Vec2{0, -1}, Vec2{0, 1}})
    {
        r.Text(tx + offset.x, ty + offset.y, L"우리의 집", {0.94f, 0.87f, 0.68f}, size, true);
    }
    r.Text(tx, ty, L"우리의 집", {0.24f, 0.18f, 0.10f}, size, true);
}

inline void DrawStoryMapPiece(Renderer& r, int piece, float x, float y, float w, float h)
{
    // Chapter 1 discovery shows only the first torn portion, never the whole route.
    DrawStoryMapFragment(r, piece, x + 12, y + 10, (w - 24) * 4, (h - 20) * 2);
    if (piece == 0)
    {
        DrawStoryMapCaption(r, x + 12, y + 10, (w - 24) * 4, (h - 20) * 2);
    }
}

struct InventoryViewState
{
    int dragItem = -1, dragSource = -1;
    bool mapOpen = false;
    int selectedPiece = -1;
    int selectedItem = -1;

    bool Back()
    {
        if (selectedPiece >= 0 || selectedItem >= 0)
        {
            selectedPiece = selectedItem = -1;
            return true;
        }
        if (mapOpen)
        {
            mapOpen = false;
            return true;
        }
        return false;
    }
};

inline void DrawWrappedInfo(Renderer& r, float x, float y, float width, const std::wstring& text)
{
    const auto rows = r.WrapText(text, width, 0.8f);
    for (size_t row = 0; row < rows.size(); ++row)
    {
        r.Text(x, y + static_cast<float>(row) * 25, rows[row], {0.94f, 0.9f, 0.78f}, 0.8f);
    }
}

struct StoryMapLayout
{
    float x, y, w, h;

    explicit StoryMapLayout(int width, int height)
    {
        w = (std::min)(960.0f, width - 48.0f);
        h = (std::min)(640.0f, height - 48.0f);
        x = (width - w) * 0.5f;
        y = (height - h) * 0.5f;
    }
};

inline void DrawStoryMapPanel(Renderer& r,
                              int width,
                              int height,
                              unsigned pieces,
                              const InventoryViewState& state,
                              int mouseX,
                              int mouseY)
{
    StoryMapLayout p(width, height);
    r.Rect(0, 0, static_cast<float>(width), static_cast<float>(height), {0, 0, 0, 0.85f});
    r.Rect(p.x - 2, p.y - 2, p.w + 4, p.h + 4, {0.65f, 0.61f, 0.46f});
    r.Rect(p.x, p.y, p.w, p.h, {0.12f, 0.17f, 0.2f});
    r.Text(p.x + 24, p.y + 16, StoryMapName(pieces));
    float mx = p.x + 32, my = p.y + 68, mw = p.w - 64, mh = p.h - 240;
    r.Rect(mx, my, mw, mh, {0.075f, 0.10f, 0.12f});
    Vec2 cursor{(mouseX - mx) / mw, (mouseY - my) / mh};
    for (int i = 0; i < 8; ++i)
    {
        if (pieces & (1u << i))
        {
            DrawStoryMapFragment(r,
                                 i,
                                 mx,
                                 my,
                                 mw,
                                 mh,
                                 state.selectedPiece == i ||
                                     StoryMapContains(StoryMapPolygon(i), cursor));
            if (i == 0)
                DrawStoryMapCaption(r, mx, my, mw, mh);
        }
    }

    if (state.selectedPiece == 0)
    {
        DrawWrappedInfo(r,
                        mx,
                        my + mh + 18,
                        mw,
                        L"이상한 크리처가 가지고 있던 지도 조각이다. 「우리의 집」이라는 글자와 "
                        L"어딘가로 향하는 "
                        L"길이 그려져 있다. 이 길을 따라가면 뭐가 나올까?");
    }
    else if (state.selectedPiece >= 0)
    {
        DrawWrappedInfo(r, mx, my + mh + 18, mw, L"모험 중 모은 지도 조각이다.");
    }
    else
    {
        r.Text(mx,
               my + mh + 18,
               L"모은 지도 조각을 클릭하면 자세히 살펴볼 수 있습니다.",
               {0.73f, 0.77f, 0.72f},
               0.8f);
    }
    r.Text(mx, p.y + p.h - 34, L"E 인벤토리로 돌아가기", {0.7f, 0.76f, 0.74f}, 0.8f);
}

inline void ClickStoryMap(
    int width, int height, int x, int y, unsigned pieces, InventoryViewState& state)
{
    StoryMapLayout p(width, height);
    Vec2 cursor{(x - p.x - 32) / (p.w - 64), (y - p.y - 68) / (p.h - 240)};
    for (int i = 0; i < 8; ++i)
    {
        if ((pieces & (1u << i)) && StoryMapContains(StoryMapPolygon(i), cursor))
        {
            state.selectedPiece = i;
            return;
        }
    }
}