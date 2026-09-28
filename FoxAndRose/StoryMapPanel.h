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
    const auto& map = SharedWorldMap();
    for (int yy = 0; yy < WorldMap::Height; ++yy)
    {
        for (int xx = 0; xx < WorldMap::Width; ++xx)
        {
            Vec2 a{xx / float(WorldMap::Width), yy / float(WorldMap::Height)};
            Vec2 b{(xx + 1) / float(WorldMap::Width), (yy + 1) / float(WorldMap::Height)};
            if (!StoryMapContains(polygon, a) || !StoryMapContains(polygon, b) ||
                !StoryMapContains(polygon, {a.x, b.y}) || !StoryMapContains(polygon, {b.x, a.y}))
            {
                continue;
            }
            Color color = WorldMap::Tint(map.At(xx, yy));
            color.a = 0.58f;
            Vec2 p = project(a);
            r.Rect(p.x, p.y, w / WorldMap::Width + 0.2f, h / WorldMap::Height + 0.2f, color);
        }
    }
    for (int i = 0; i < 8; ++i)
    {
        Vec2 normalized{map.regions[i].x / WorldMap::Width, map.regions[i].y / WorldMap::Height};
        if (!StoryMapContains(polygon, normalized))
        {
            continue;
        }
        Vec2 p = project(normalized);
        r.Ellipse(p, w * 0.013f, h * 0.019f, {0.73f, 0.59f, 0.34f, 0.8f});
        r.Text(p.x, p.y, std::to_wstring(i + 1), {0.2f, 0.22f, 0.15f}, 0.62f, true, true);
    }
}

// Captions are a final layer, after every recovered piece and its illustration.
inline void DrawStoryMapCaption(Renderer& r, float x, float y, float w, float h)
{
    Vec2 last = SharedWorldMap().regions[7];
    float tx = x + w * last.x / WorldMap::Width;
    float ty = y + h * last.y / WorldMap::Height - 22;
    for (Vec2 offset : {Vec2{-1, 0}, Vec2{1, 0}, Vec2{0, -1}, Vec2{0, 1}})
    {
        r.Text(tx + offset.x, ty + offset.y, L"우리의 집", {0.94f, 0.87f, 0.68f}, 0.7f, true);
    }
    r.Text(tx, ty, L"우리의 집", {0.24f, 0.18f, 0.10f}, 0.7f, true);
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