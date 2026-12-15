#pragma once
#include "Profiler.h"
#include "Renderer.h"
#include "RpgProgression.h"
#include "StoryMapPanel.h"
#include <algorithm>
#include <array>
#include <string>

constexpr int PotionRecovery = 45;

struct InventoryStatus
{
    bool meleeEquipped = false, rangedEquipped = false, healingEquipped = false,
         equipTutorial = false;
    int level = 1;
    int experience = 0;
    int attack = 18;
    int maxHp = 100;
    int hp = 100;
    int defense = 2;
    std::wstring effects = L"없음";
    std::array<bool, 4> skillsUnlocked{{false, false, false, false}};
    bool showSampleEffect = true;
    // Stones, medicine, scrap, preserved food, household supplies, creature hide.
    std::array<int, 10> items{};
    unsigned mapPieces = 0;
};

// Logical slots persist across redraws. Counts remain owned by the game systems.
struct InventorySlotOrder
{
    std::array<int, 30> slots;

    InventorySlotOrder()
    {
        slots.fill(-1);
    }
};

inline InventorySlotOrder& InventoryOrder()
{
    static InventorySlotOrder order;
    return order;
}

inline bool StoryItem(int id)
{
    return id == 3 || id == 4 || id == 6 || id == 7 || id == 9;
}

inline const std::array<int, 30>& InventorySlots(const InventoryStatus& status)
{
    auto& slots = InventoryOrder().slots;
    auto carried = [&](int id)
    {
        return id >= 0 && id < static_cast<int>(status.items.size()) && status.items[id] > 0 &&
               !(id == 8 && status.meleeEquipped) && !(id == 0 && status.rangedEquipped) &&
               !(id == 1 && status.healingEquipped);
    };
    for (int& id : slots)
        if (!carried(id))
            id = -1;
    for (int id = 0; id < static_cast<int>(status.items.size()); ++id)
    {
        if (!carried(id) || std::find(slots.begin(), slots.end(), id) != slots.end())
            continue;
        const bool story = StoryItem(id);
        for (int slot = story ? 20 : 0; slot < (story ? 30 : 20); ++slot)
            if (slots[slot] < 0)
            {
                slots[slot] = id;
                break;
            }
    }
    return slots;
}

struct InventoryLayout
{
    float left, top, cell, gridLeft, gridTop, gearX;

    explicit InventoryLayout(int width, int height)
    {
        const float w = (std::min)(900.0f, width - 48.0f), h = (std::min)(610.0f, height - 48.0f);
        left = (width - w) * 0.5f;
        top = (height - h) * 0.5f;
        cell = (std::min)((w * 0.55f - 32) / 5, (h - 130 - 5 * 8 - 20) / 6);
        gridLeft = left + w - 28 - cell * 5 - 32;
        gridTop = top + 74;
        gearX = gridLeft - cell - 28;
    }

    float GearY(int gear) const
    {
        return gridTop + gear * (cell + 8);
    }

    int Hit(float x, float y) const
    {
        if (x >= left + 28 && x < left + 28 + cell && y >= GearY(0) + (cell + 8) * 0.5f &&
            y < GearY(0) + (cell + 8) * 0.5f + cell)
            return -4;
        for (int gear = 0; gear < 2; ++gear)
            if (x >= gearX && x < gearX + cell && y >= GearY(gear) && y < GearY(gear) + cell)
                return -2 - gear;
        for (int slot = 0; slot < 30; ++slot)
        {
            float sx = gridLeft + (slot % 5) * (cell + 8);
            float sy = gridTop + (slot / 5) * (cell + 8) + (slot >= 20 ? 20 : 0);
            if (x >= sx && x < sx + cell && y >= sy && y < sy + cell)
                return slot;
        }
        return -1;
    }
};

inline void DrawEquipmentItem(Renderer& r, int item, Vec2 center, float scale = 1)
{
    if (item == 8)
        r.DrawModelCentered(Renderer::Model::Axe, center, scale, -0.9f);
    if (item == 0)
    {
        r.Ellipse({center.x - 5.5f * scale, center.y + 3 * scale},
                  11 * scale,
                  8 * scale,
                  {0.43f, 0.47f, 0.44f});
        r.Ellipse({center.x + 6.5f * scale, center.y - 4 * scale},
                  10 * scale,
                  7 * scale,
                  {0.65f, 0.67f, 0.58f});
    }
}

inline bool ReleaseInventoryItem(
    int width, int height, int x, int y, const InventoryStatus& status, InventoryViewState& view)
{
    const int item = view.dragItem, source = view.dragSource;
    view.dragItem = view.dragSource = -1;
    if (item < 0 || item >= int(status.items.size()) || status.items[item] <= 0 || view.mapOpen ||
        view.selectedItem >= 0)
        return false;
    const int target =
        InventoryLayout(width, height).Hit(static_cast<float>(x), static_cast<float>(y));
    auto& slots = InventoryOrder().slots;
    if ((target == -2 && item == 8) || (target == -3 && item == 0) || (target == -4 && item == 1))
    {
        if (item == 8)
            Journey().axeEquipped = true;
        else if (item == 0)
            Journey().stoneEquipped = true;
        else
            Journey().medicineEquipped = true;
        if (source >= 0)
            slots[source] = -1;
        return true;
    }
    if (target >= 0 && target < 30 && (StoryItem(item) == (target >= 20)) &&
        (source >= 0 || slots[target] < 0))
    {
        if (source >= 0)
            slots[source] = slots[target];
        if (source == -4)
            Journey().medicineEquipped = false;
        if (source == -2)
            Journey().axeEquipped = false;
        if (source == -3)
            Journey().stoneEquipped = false;
        slots[target] = item;
        return true;
    }
    return false;
}

inline void DrawInventoryItem(Renderer& r, int i, Vec2 center, float s)
{
    float cx = center.x, cy = center.y;
    if (i == 0)
    {
        DrawEquipmentItem(r, i, {cx, cy}, s);
    }
    else if (i == 1)
    {
        r.Rect(cx - 10 * s, cy - 10 * s, 20 * s, 25 * s, {0.75f, 0.8f, 0.7f});
        r.Rect(cx - 7 * s, cy - 16 * s, 14 * s, 6 * s, {0.43f, 0.22f, 0.14f});
        r.Rect(cx - 6 * s, cy, 12 * s, 3 * s, {0.75f, 0.17f, 0.13f});
        r.Rect(cx - 1.5f * s, cy - 4.5f * s, 3 * s, 12 * s, {0.75f, 0.17f, 0.13f});
    }
    else if (i == 2)
    {
        r.Line(
            {cx - 14 * s, cy + 10 * s}, {cx + 11 * s, cy - 10 * s}, 7 * s, {0.54f, 0.37f, 0.21f});
        r.Line({cx - 10 * s, cy - 10 * s}, {cx + 14 * s, cy + 6 * s}, 5 * s, {0.47f, 0.55f, 0.53f});
    }
    else if (i == 3)
    {
        r.Rect(cx - 12 * s, cy - 10 * s, 24 * s, 24 * s, {0.65f, 0.53f, 0.25f});
        r.Ellipse({cx, cy - 10 * s}, 12 * s, 4 * s, {0.79f, 0.79f, 0.64f});
    }
    else if (i == 4)
    {
        r.Rect(cx - 14 * s, cy - 6 * s, 28 * s, 20 * s, {0.65f, 0.79f, 0.71f});
        r.Rect(cx - 3 * s, cy - 6 * s, 6 * s, 20 * s, {0.36f, 0.48f, 0.4f});
    }
    else if (i == 5)
    {
        r.Ellipse({cx, cy}, 17 * s, 11 * s, {0.48f, 0.32f, 0.19f});
        r.Ellipse({cx - 5 * s, cy - 2 * s}, 7 * s, 5 * s, {0.62f, 0.44f, 0.28f});
    }
    else if (i == 9)
    {
        const Vec2 root{cx + 6 * s, cy - 12 * s}, bend{cx + 4 * s, cy + 4 * s},
            tip{cx - 13 * s, cy + 17 * s};
        r.Quad({cx - 3 * s, root.y},
               {cx + 15 * s, root.y},
               bend,
               {cx - 5 * s, cy + 2 * s},
               {0.97f, 0.9f, 0.68f});
        r.Triangle({cx - 5 * s, cy + 2 * s}, bend, tip, {1, 0.96f, 0.80f});
        r.Triangle({cx + 15 * s, root.y}, bend, tip, {0.79f, 0.67f, 0.43f});
        r.Ellipse(root, 9 * s, 4 * s, {0.66f, 0.5f, 0.31f});
        r.Ellipse(root, 6 * s, 2 * s, {0.36f, 0.24f, 0.16f});
    }
    else if (i == 8)
    {
        DrawEquipmentItem(r, i, {cx, cy}, s);
    }
    else if (i == 6)
    {
        r.Line({cx - 15 * s, cy + 5 * s}, {cx + 14 * s, cy - 5 * s}, 14 * s, {0.45f, 0.28f, 0.12f});
        r.Line({cx - 15 * s, cy + s}, {cx + 13 * s, cy - 9 * s}, 2 * s, {0.68f, 0.42f, 0.18f});
        r.Ellipse({cx + 14 * s, cy - 5 * s}, 5 * s, 7 * s, {0.76f, 0.57f, 0.3f});
        r.Ellipse({cx + 14 * s, cy - 5 * s}, 3 * s, 4 * s, {0.54f, 0.33f, 0.15f});
        r.Ellipse({cx + 14 * s, cy - 5 * s}, 2 * s, 3 * s, {0.92f, 0.71f, 0.4f});
    }
    else if (i == 7)
    {
        r.Line({cx + 11 * s, cy}, {cx + 17 * s, cy + 15 * s}, 4 * s, {0.72f, 0.54f, 0.28f});
        for (int loop = 0; loop < 3; ++loop)
        {
            r.Ellipse({cx, cy + (loop - 1) * 5 * s}, 14 * s, 6 * s, {0.74f, 0.62f, 0.39f});
            r.Ellipse({cx, cy + (loop - 1) * 5 * s}, 9 * s, 3 * s, Color(0.085f, 0.10f, 0.17f));
        }
    }
}

// Keep colors separate from layout so future levels can supply their own palette.
struct InventoryTheme
{
    Color background{0.19f, 0.22f, 0.34f, 1};
    Color border{0.59f, 0.63f, 0.79f, 1};
    Color slot{0.085f, 0.10f, 0.17f, 1};
    Color highlight{0.9f, 0.76f, 0.4f, 1};
};

inline void DrawInventoryPanel(Renderer& r,
                               int width,
                               int height,
                               const InventoryStatus& status,
                               int mouseX,
                               int mouseY,
                               const InventoryViewState& view,
                               const InventoryTheme& theme = InventoryTheme())
{
    ProfileScope profileScope(ProfileMetric::InventoryRender);
    float w = (std::min)(900.0f, width - 48.0f), h = (std::min)(610.0f, height - 48.0f);
    float left = (width - w) * 0.5f, top = (height - h) * 0.5f;
    r.Rect(
        0, 0, static_cast<float>(width), static_cast<float>(height), {0.01f, 0.02f, 0.015f, 0.8f});
    r.Rect(left - 2, top - 2, w + 4, h + 4, theme.border);
    r.Rect(left, top, w, h, theme.background);
    r.Text(left + 28, top + 18, L"스테이터스", {0.97f, 0.84f, 0.55f});
    r.Text(left + 28, top + h - 38, L"E 닫기", {0.7f, 0.78f, 0.68f});
    float cell = (std::min)((w * 0.55f - 32) / 5, (h - 130 - 5 * 8 - 20) / 6);
    float gridLeft = left + w - 28 - cell * 5 - 32, gridTop = top + 74;
    r.Text(gridLeft, top + 18, L"인벤토리", {0.78f, 0.83f, 0.72f});
    int hovered = -1;
    static const wchar_t* names[] = {L"돌",
                                     L"회복약",
                                     L"고철",
                                     L"보존식",
                                     L"생필품",
                                     L"크리처 가죽",
                                     L"통나무",
                                     L"로프",
                                     L"도끼",
                                     L"송곳니"};
    const auto& slots = InventorySlots(status);
    for (int slot = 0; slot < 30; ++slot)
    {
        // First twenty slots are ordinary items; the last ten are story-only.
        int i = slots[slot];
        float x = gridLeft + (slot % 5) * (cell + 8);
        float y = gridTop + (slot / 5) * (cell + 8) + (slot >= 20 ? 20 : 0);
        bool occupied = i >= 0 && i < static_cast<int>(status.items.size()) && status.items[i] > 0;
        bool hover =
            occupied && mouseX >= x && mouseX < x + cell && mouseY >= y && mouseY < y + cell;
        if (hover)
            hovered = i;
        r.Rect(x, y, cell, cell, hover ? theme.highlight : theme.border);
        r.Rect(x + 1, y + 1, cell - 2, cell - 2, theme.slot);
        if (!occupied || (view.dragItem == i && view.dragSource == slot))
            continue;
        float cx = x + cell * 0.5f, cy = y + cell * 0.42f, s = cell / 64;
        DrawInventoryItem(r, i, {cx, y + cell * 0.5f}, s);
        if (i != 8)
            r.Text(x + cell - 5,
                   y + cell - 5,
                   std::to_wstring(status.items[i]),
                   {1, 0.93f, 0.7f},
                   1,
                   false,
                   false,
                   true);
    }
    float cx = (left + 28 + gridLeft - 24) * 0.5f;
    const InventoryLayout layout(width, height);
    r.Character({(left + 28 + cell + layout.gearX) * 0.5f, top + 220}, 1.65f, 0, 0, false);
    for (int gear = 0; gear < 2; ++gear)
    {
        const float gx = layout.gearX, gy = layout.GearY(gear);
        const bool equipped = gear == 0 ? status.meleeEquipped : status.rangedEquipped;
        r.Rect(
            gx, gy, cell, cell, status.equipTutorial && gear == 0 ? theme.highlight : theme.border);
        r.Rect(gx + 1, gy + 1, cell - 2, cell - 2, theme.slot);
        if (!equipped || view.dragSource == -2 - gear)
        {
            const float x = gx + cell * 0.5f, y = gy + cell * 0.5f, s = cell / 64;
            const Color faint{0.80f, 0.84f, 0.79f, 0.18f};
            if (gear == 0)
            {
                r.Quad({x - 3 * s, y + 8 * s},
                       {x + 3 * s, y + 8 * s},
                       {x + 3 * s, y - 12 * s},
                       {x - 3 * s, y - 12 * s},
                       faint);
                r.Triangle(
                    {x - 3 * s, y - 12 * s}, {x + 3 * s, y - 12 * s}, {x, y - 19 * s}, faint);
                r.Line({x - 9 * s, y + 9 * s}, {x + 9 * s, y + 9 * s}, 3 * s, faint);
                r.Line({x, y + 11 * s}, {x, y + 19 * s}, 4 * s, faint);
            }
            else
            {
                for (int i = 0; i < 12; ++i)
                {
                    float a = -1.5707963f + i * 3.1415926f / 12;
                    float b = a + 3.1415926f / 12;
                    r.Line({x - 7 * s + 17 * s * std::cos(a), y + 19 * s * std::sin(a)},
                           {x - 7 * s + 17 * s * std::cos(b), y + 19 * s * std::sin(b)},
                           2 * s,
                           faint);
                }
                r.Line({x - 7 * s, y - 19 * s}, {x - 7 * s, y + 19 * s}, s, faint);
            }
        }
        if (equipped && view.dragSource != -2 - gear)
        {
            DrawEquipmentItem(
                r, gear == 0 ? 8 : 0, {gx + cell * 0.5f, gy + cell * 0.5f}, cell / 64);
            if (gear == 1)
                r.Text(gx + cell - 5,
                       gy + cell - 5,
                       std::to_wstring(status.items[0]),
                       {1, 0.93f, 0.7f},
                       1,
                       false,
                       false,
                       true);
        }
    }
    {
        float gx = left + 28, gy = layout.GearY(0) + (cell + 8) * 0.5f;
        r.Rect(gx, gy, cell, cell, theme.border);
        r.Rect(gx + 1, gy + 1, cell - 2, cell - 2, theme.slot);
        Vec2 center{gx + cell * 0.5f, gy + cell * 0.5f};
        if (status.healingEquipped && view.dragSource != -4)
        {
            DrawInventoryItem(r, 1, center, cell / 64);
            r.Text(gx + cell - 5,
                   gy + cell - 5,
                   std::to_wstring(status.items[1]),
                   Color(),
                   1,
                   false,
                   false,
                   true);
        }
        else
        {
            r.Rect(center.x - 3, center.y - 14, 6, 28, {0.8f, 0.84f, 0.79f, 0.18f});
            r.Rect(center.x - 14, center.y - 3, 28, 6, {0.8f, 0.84f, 0.79f, 0.18f});
        }
    }
    if (view.dragItem >= 0)
        DrawInventoryItem(
            r, view.dragItem, {static_cast<float>(mouseX), static_cast<float>(mouseY)}, cell / 64);
    r.Text(left + 28,
           top + 264,
           L"LV " + std::to_wstring(status.level),
           {1, 0.9f, 0.6f},
           1,
           false,
           true);
    float barX = left + 100, barY = top + 252;
    float barWidth = gridLeft - 28 - barX;
    int baseline = RpgProgression::Threshold(status.level);
    int next = RpgProgression::Threshold(status.level + 1);
    bool maxLevel = status.level >= RpgProgression::MaxLevel;
    float progress =
        maxLevel ? 1.0f : (status.experience - baseline) / static_cast<float>(next - baseline);
    progress = (std::max)(0.0f, (std::min)(1.0f, progress));
    r.Rect(barX, barY, barWidth, 24, theme.slot);
    r.Rect(barX, barY, barWidth * progress, 24, {0.55f, 0.65f, 0.86f});
    std::wstring xp = maxLevel ? L"MAX"
                               : std::to_wstring(status.experience - baseline) + L" / " +
                                     std::to_wstring(next - baseline);
    r.Text(barX + barWidth * 0.5f, barY + 12, xp, {1, 1, 1}, 1, true, true);
    float statusWidth = gridLeft - 24 - (left + 28);
    r.Text(left + 28, top + 302, L"MHP " + std::to_wstring(status.maxHp));
    r.Text(left + 28 + statusWidth / 3, top + 302, L"ATK " + std::to_wstring(status.attack));
    r.Text(left + 28 + statusWidth * 2 / 3, top + 302, L"DFS " + std::to_wstring(status.defense));

    std::wstring tooltip = hovered >= 0 ? names[hovered] : L"";
    std::wstring detail;
    auto contains = [&](float x, float y, float size)
    {
        return mouseX >= x && mouseX < x + size && mouseY >= y && mouseY < y + size;
    };
    const float iconSize = (std::min)(48.0f, (statusWidth - 40) / 5);
    for (int skill = 0; skill < 4; ++skill)
    {
        float x = left + 28 + skill * (iconSize + 10), y = top + 353;
        bool unlocked = status.skillsUnlocked[skill];
        bool hover = contains(x, y, iconSize);
        r.Rect(x, y, iconSize, iconSize, hover ? theme.highlight : theme.border);
        r.Rect(x + 2, y + 2, iconSize - 4, iconSize - 4, theme.slot);
        float centerX = x + iconSize * 0.5f, centerY = y + iconSize * 0.5f;
        Color ink = unlocked ? Color(0.98f, 0.68f, 0.25f) : Color(0.26f, 0.29f, 0.34f);
        if (skill == 0)
        {
            r.Quad({centerX - 13, centerY - 9},
                   {centerX - 4, centerY - 9},
                   {centerX + 1, centerY + 2},
                   {centerX - 13, centerY + 7},
                   ink);
            r.Quad({centerX - 13, centerY + 2},
                   {centerX + 2, centerY},
                   {centerX + 14, centerY + 6},
                   {centerX + 14, centerY + 11},
                   ink);
            r.Rect(centerX - 13, centerY + 9, 27, 3, ink);
            r.Line({centerX - 3, centerY + 1}, {centerX + 2, centerY + 4}, 2, theme.slot);
        }
        else if (skill == 1)
        {
            r.Quad({centerX - 12, y + 10},
                   {centerX + 12, y + 10},
                   {centerX + 10, centerY + 8},
                   {centerX - 10, centerY + 8},
                   ink);
            r.Triangle({centerX - 10, centerY + 8},
                       {centerX + 10, centerY + 8},
                       {centerX, y + iconSize - 7},
                       ink);
        }
        else if (skill == 2)
        {
            r.Ellipse({centerX, centerY}, 14, 8, ink);
            r.Ellipse({centerX, centerY}, 4, 6, theme.slot);
        }
        else
        {
            r.Line({centerX - 11, centerY}, {centerX + 11, centerY}, 6, ink);
            r.Line({centerX, centerY - 11}, {centerX, centerY + 11}, 6, ink);
        }
        if (!unlocked)
        {
            // A separate lock silhouette makes the state clear without relying on color alone.
            float lockX = x + iconSize - 11, lockY = y + iconSize - 12;
            r.Ellipse({lockX, lockY - 4}, 5, 6, {0.64f, 0.66f, 0.7f});
            r.Ellipse({lockX, lockY - 4}, 3, 4, theme.slot);
            r.Rect(lockX - 6, lockY - 2, 12, 9, {0.64f, 0.66f, 0.7f});
        }
        if (hover)
        {
            tooltip = skill == 0 ? L"대쉬" : L"스킬" + std::to_wstring(skill + 1);
            detail =
                skill == 0 ? L"Shift를 누르고 이동하면 스태미나를 소모해 이동 속도 1.5배" : L"";
            if (!unlocked)
            {
                detail.clear();
            }
        }
    }

    if (status.mapPieces)
    {
        float skillsRight = left + 28 + 4 * iconSize + 3 * 10;
        float x = (skillsRight + gridLeft - 24 - iconSize) * 0.5f, y = top + 353;
        bool hover = contains(x, y, iconSize);
        r.Rect(x, y, iconSize, iconSize, hover ? theme.highlight : theme.border);
        r.Rect(x + 2, y + 2, iconSize - 4, iconSize - 4, theme.slot);
        r.Quad({x + 9, y + 10},
               {x + iconSize - 10, y + 7},
               {x + iconSize - 7, y + iconSize - 10},
               {x + 12, y + iconSize - 7},
               {0.82f, 0.75f, 0.54f});
        r.Line({x + 14, y + iconSize - 15}, {x + iconSize - 14, y + 15}, 2, {0.36f, 0.33f, 0.23f});
        if (hover)
        {
            tooltip = StoryMapName(status.mapPieces);
            detail.clear();
        }
    }
    int effectSlot = 0;
    auto drawEffect = [&](const std::wstring& time, const std::wstring& description, bool sample)
    {
        float x = left + 28 + effectSlot++ * (iconSize + 10), y = top + 430;
        bool hover = contains(x, y, iconSize);
        r.Rect(x, y, iconSize, iconSize, hover ? theme.highlight : theme.border);
        r.Rect(x + 2, y + 2, iconSize - 4, iconSize - 4, {0.16f, 0.3f, 0.36f});
        float cx = x + iconSize * 0.5f, cy = y + iconSize * 0.5f;
        if (sample)
        {
            r.Rect(cx - 13, cy - 10, 26, 21, {0.87f, 0.81f, 0.58f});
            r.Line({cx, cy - 10}, {cx, cy + 11}, 2, theme.slot);
            r.Line({cx - 9, cy - 4}, {cx - 3, cy - 4}, 1, theme.slot);
            r.Line({cx + 3, cy - 4}, {cx + 9, cy - 4}, 1, theme.slot);
        }
        else
        {
            r.Ellipse({cx, cy}, 11, 13, {0.52f, 0.81f, 0.92f});
            r.Ellipse({cx, cy}, 6, 8, theme.slot);
        }
        if (hover)
        {
            tooltip = time.empty() ? description : time;
            detail = time.empty() ? L"" : description;
        }
    };
    if (status.showSampleEffect)
    {
        drawEffect(L"10:00", L"튜토리얼 중", true);
    }
    if (!status.effects.empty() && status.effects != L"없음")
    {
        drawEffect(L"", status.effects, false);
    }

    if (!tooltip.empty() && view.dragItem < 0 && view.selectedItem < 0)
    {
        float tooltipWidth = tooltip == L"대쉬" ? 320.0f : 206.0f;
        auto detailLines = r.WrapText(detail, tooltipWidth - 24, 0.85f);
        float tooltipHeight = detail.empty() ? 38.0f : 42.0f + 24.0f * detailLines.size();
        float tx = (std::min)(mouseX + 16.0f, width - tooltipWidth - 8);
        float ty = (std::min)(mouseY + 20.0f, height - tooltipHeight - 8);
        r.Rect(tx, ty, tooltipWidth, tooltipHeight, theme.highlight);
        r.Rect(tx + 1, ty + 1, tooltipWidth - 2, tooltipHeight - 2, {0.04f, 0.045f, 0.08f, 1});
        r.Text(tx + tooltipWidth * 0.5f, ty + 19, tooltip, {1, 0.94f, 0.77f}, 1, true, true);
        for (size_t line = 0; line < detailLines.size(); ++line)
        {
            r.Text(tx + tooltipWidth * 0.5f,
                   ty + 49 + line * 24,
                   detailLines[line],
                   Color(),
                   0.85f,
                   true,
                   true);
        }
    }
    if (view.mapOpen)
    {
        DrawStoryMapPanel(r, width, height, status.mapPieces, view, mouseX, mouseY);
    }
    else if (view.selectedItem >= 0 && view.selectedItem < int(status.items.size()))
    {
        float panelWidth = (std::min)(540.0f, width - 64.0f);
        float x = (width - panelWidth) * 0.5f, y = height * 0.5f - 100;
        r.Rect(0, 0, static_cast<float>(width), static_cast<float>(height), {0, 0, 0, 0.7f});
        r.Rect(x - 2, y - 2, panelWidth + 4, 204, theme.border);
        r.Rect(x, y, panelWidth, 200, theme.background);
        r.Text(x + 22, y + 16, names[view.selectedItem], theme.highlight);
        static const std::wstring descriptions[] = {
            L"원거리 공격에 사용하는 돌",
            L"체력을 " + std::to_wstring(PotionRecovery) + L"만큼 회복시켜 주는 회복약",
            L"떠돌이 상인과 거래할 때 쓰는 고철",
            L"근처 식료품점에서 가져온 식료품이다. 보존식이라 오래 보관할 수 있을 것 같다.",
            L"뒷골목 상자 더미에서 발견한 생필품이다. 다행히 깨끗하다.",
            L"크리처를 사냥해서 얻은 가죽",
            L"끊어진 다리를 수리하는 데 필요한 통나무다. 다리를 고치려면 세 개가 필요하다.",
            L"끊어진 다리를 수리하는 데 필요한 로프다. 통나무를 묶으려면 두 개가 필요하다.",
            L"거점에서 나올 때 챙겨 온 도끼",
            L"다리를 수리하기 직전에 마주친 거대한 크리처가 남긴 아이템이다."};
        DrawWrappedInfo(r, x + 22, y + 60, panelWidth - 44, descriptions[view.selectedItem]);
    }
}

inline void ClickInventoryPanel(int width,
                                int height,
                                int mouseX,
                                int mouseY,
                                const InventoryStatus& status,
                                InventoryViewState& view,
                                bool inspect)
{
    if (inspect)
    {
        if (view.mapOpen || view.dragItem >= 0)
            return;
        if (view.selectedItem >= 0)
        {
            view.selectedItem = -1;
            return;
        }
        const int slot = InventoryLayout(width, height).Hit(float(mouseX), float(mouseY));
        view.selectedItem = slot >= 0                              ? InventorySlots(status)[slot]
                            : slot == -2 && status.meleeEquipped   ? 8
                            : slot == -3 && status.rangedEquipped  ? 0
                            : slot == -4 && status.healingEquipped ? 1
                                                                   : -1;
        return;
    }
    if (view.mapOpen)
    {
        ClickStoryMap(width, height, mouseX, mouseY, status.mapPieces, view);
        return;
    }
    if (view.selectedItem >= 0)
    {
        return;
    }
    float w = (std::min)(900.0f, width - 48.0f), h = (std::min)(610.0f, height - 48.0f);
    float left = (width - w) * 0.5f, top = (height - h) * 0.5f;
    float cell = (std::min)((w * 0.55f - 32) / 5, (h - 130 - 5 * 8 - 20) / 6);
    float gridLeft = left + w - 28 - cell * 5 - 32, gridTop = top + 74;
    float statusWidth = gridLeft - 24 - (left + 28);
    float iconSize = (std::min)(48.0f, (statusWidth - 40) / 5);
    float skillsRight = left + 28 + 4 * iconSize + 3 * 10;
    float mx = (skillsRight + gridLeft - 24 - iconSize) * 0.5f, my = top + 353;
    if (status.mapPieces && mouseX >= mx && mouseX < mx + iconSize && mouseY >= my &&
        mouseY < my + iconSize)
    {
        view.mapOpen = true;
        view.selectedPiece = -1;
        return;
    }
    const int slot =
        InventoryLayout(width, height).Hit(static_cast<float>(mouseX), static_cast<float>(mouseY));
    int item = slot >= 0                              ? InventorySlots(status)[slot]
               : slot == -2 && status.meleeEquipped   ? 8
               : slot == -3 && status.rangedEquipped  ? 0
               : slot == -4 && status.healingEquipped ? 1
                                                      : -1;
    if (item >= 0)
    {
        view.dragItem = item;
        view.dragSource = slot;
    }
}
