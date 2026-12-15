#include "stdafx.h"
#include "Profiler.h"
#include "GuideIcons.h"
#include "Chapter1.h"
#include "Chapter1Models.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <random>
#include <utility>
#include <queue>
#include <functional>
#include <numeric>
#include <windows.h>
#include <mmsystem.h>
#include <cstdint>
#include <cstring>
#pragma comment(lib, "winmm.lib")

namespace
{
Color Shade(Color c, float scale)
{
    return {c.r * scale, c.g * scale, c.b * scale, c.a};
}

float Distance(Vec2 a, Vec2 b)
{
    float x = a.x - b.x, y = a.y - b.y;
    return std::sqrt(x * x + y * y);
}

const Chapter1ModelSize* ChapterModel(int kind, float width, float depth, unsigned variant = 0)
{
    const bool turned = depth > width;
    const char* crates[] = {"Chapter1/Crate_Light_Intact",
                            kind == 16 ? "Chapter1/Crate_Brown_Intact"
                                       : "Chapter1/Crate_Brown_Damaged",
                            "Chapter1/Crate_Dark_Intact"};
    const char* name =
        kind == 0
            ? (turned ? "Chapter1/Concrete_Wall_Panel_Turned" : "Chapter1/Concrete_Wall_Panel")
        : kind == 7 ? (turned ? "Chapter1/Fence_Panel_Turned" : "Chapter1/Fence_Panel")
        : kind == 8 ? "Chapter1/Chapter1_Sealed_Building"
        : kind == 9 ? (turned ? "Chapter1/Crate_Pile_Turned" : "Chapter1/Crate_Pile")
        : kind == 4 || kind == 16 ? crates[variant % 3]
        : kind == 10              ? "Chapter1/Camp_Cot"
        : kind == 11              ? (width >= 1 ? "Chapter1/Dining_Table" : "Chapter1/Dining_Chair")
        : kind == 12              ? "Chapter1/Campfire"
        : kind == 13 || kind == 20
            ? (turned ? "Chapter1/Timber_Barricade_Turned" : "Chapter1/Timber_Barricade")
        : kind == 14 ? "Chapter1/Weapon_Rack"
                     : nullptr;
    for (const auto& model : Chapter1ModelSizes)
    {
        if (name && std::strcmp(name, model.name) == 0)
        {
            return &model;
        }
    }
    return nullptr;
}

} // namespace

Chapter1::~Chapter1()
{
    StopSound();
}

void Chapter1::StopSound()
{
    PlaySoundW(nullptr, nullptr, 0);
}

void Chapter1::PlaySoundCue()
{
    // A short, quiet two-part rasp. Static storage outlives asynchronous playback.
    static const std::vector<unsigned char> wave = []
    {
        const int rate = 22050, count = rate;
        std::vector<unsigned char> data(44 + count * 2, 0);
        auto put16 = [&](int at, unsigned value)
        {
            data[at] = static_cast<unsigned char>(value);
            data[at + 1] = static_cast<unsigned char>(value >> 8);
        };
        auto put32 = [&](int at, unsigned value)
        {
            for (int b = 0; b < 4; ++b)
                data[at + b] = static_cast<unsigned char>(value >> (b * 8));
        };
        std::memcpy(data.data(), "RIFF", 4);
        put32(4, 36 + count * 2);
        std::memcpy(data.data() + 8, "WAVEfmt ", 8);
        put32(16, 16);
        put16(20, 1);
        put16(22, 1);
        put32(24, rate);
        put32(28, rate * 2);
        put16(32, 2);
        put16(34, 16);
        std::memcpy(data.data() + 36, "data", 4);
        put32(40, count * 2);
        for (int i = 0; i < count; ++i)
        {
            float t = i / static_cast<float>(rate), local = t < 0.48f ? t : t - 0.52f;
            float envelope = local > 0 && local < 0.4f ? std::sin(local / 0.4f * 3.14159265f) : 0;
            float tone = std::sin(6.2831853f * (170 * t + 12 * std::sin(t * 9)));
            float rasp = std::sin(6.2831853f * 391 * t) * std::sin(6.2831853f * 53 * t);
            auto sample = static_cast<std::int16_t>(envelope * (tone * 2200 + rasp * 900));
            put16(44 + i * 2, static_cast<std::uint16_t>(sample));
        }
        return data;
    }();
    PlaySoundW(
        reinterpret_cast<LPCWSTR>(wave.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

void Chapter1::AddBox(float x, float y, float w, float d, float h, Color c, bool solid, int kind)
{
    // Tile complete panels at one scale instead of stretching their narrow axis.
    const auto* model = ChapterModel(kind, w, d);
    if ((kind == 0 || kind == 7) && model)
    {
        bool horizontal = w > d;
        float length = horizontal ? w : d;
        const float nativeLength = horizontal ? model->w : model->d;
        const float maxScale = h / (model->h * GroundScale);
        // Overlap projecting feet/caps; the authored structural span is 3 m.
        const float stride = 3.0f;
        const int count = (std::max)(1,
                                     1 + static_cast<int>(std::ceil(
                                             (length / maxScale - nativeLength) / stride)));
        const float scale = length / (nativeLength + stride * (count - 1));
        const float panelW = model->w * scale, panelD = model->d * scale;
        for (int i = 0; i < count; ++i)
        {
            const float offset = stride * scale * i;
            m_Boxes.push_back({x + (horizontal ? offset : (w - panelW) * 0.5f),
                               y + (horizontal ? (d - panelD) * 0.5f : offset),
                               panelW,
                               panelD,
                               model->h * scale * GroundScale,
                               c,
                               solid,
                               kind});
        }
        return;
    }
    if (model)
    {
        float scale = (std::min)(w / model->w, d / model->d);
        if (kind == 13 || kind == 20)
        {
            scale = w > d ? w / model->w : d / model->d;
        }
        // Buildings fit their ground footprint; height follows the same scale.
        if (kind != 16 && kind != 8)
        {
            scale = (std::min)(scale, h / (model->h * GroundScale));
        }
        if (kind == 9)
        {
            // One shared authored pile size, including rotated placements.
            scale = 1.28f / (model->h * GroundScale);
        }
        const float layerHeight = model->h * scale * GroundScale;
        const int layers =
            kind == 16 ? (std::max)(1, static_cast<int>(std::ceil(h / layerHeight))) : 1;
        if (kind == 13 || kind == 20)
        {
            x += (w - model->w * scale) * 0.5f;
            y += (d - model->d * scale) * 0.5f;
        }
        w = model->w * scale;
        d = model->d * scale;
        h = layerHeight * layers;
    }
    m_Boxes.push_back({x, y, w, d, h, c, solid, kind});
}

void Chapter1::Building(float x, float y, float w, float d)
{
    const Color wall{0.43f, 0.47f, 0.41f};
    // Open roof and a wide doorway in the near wall. Short segments sort correctly.
    for (float offset = 0; offset < w; offset += 1)
    {
        AddBox(x + offset, y, 0.94f, 0.4f, 2.3f + 0.35f * std::sin(offset * 2), wall);
        if (offset < w * 0.5f - 1.5f || offset > w * 0.5f + 0.5f)
            AddBox(x + offset, y + d - 0.4f, 0.94f, 0.4f, 0.65f, wall);
    }
    for (float offset = 1; offset < d - 1; offset += 1)
    {
        AddBox(x, y + offset, 0.4f, 0.94f, 1.6f, wall);
        AddBox(x + w - 0.4f, y + offset, 0.4f, 0.94f, 1.15f, wall);
    }
    for (float offset = 0; offset < w; offset += 1.25f)
    {
        m_Plants.push_back({x + offset, y + 0.2f, 0.65f});
        m_Plants.push_back({x + offset, y + d - 0.2f, 0.35f});
    }
}

Chapter1::Chapter1()
{
    InitializeScene();
    const Color concrete{0.36f, 0.40f, 0.34f};
    const Color crates{0.43f, 0.34f, 0.23f};
    // Solid footprints represent buildings with no accessible interior.
    AddBox(1, 14, 7, 9, 5.4f, concrete, true, 8);
    AddBox(11, 8, 6, 9, 6.6f, concrete, true, 8);
    AddBox(24, 1, 7, 8, 7.2f, concrete, true, 8);
    AddBox(24, 20, 7, 9, 4.8f, concrete, true, 8);
    // The authored shell is split so actors can sort between its individual walls.
    for (size_t i = 0; i < sizeof(Chapter1BaseWalls) / sizeof(Chapter1BaseWalls[0]); ++i)
    {
        const auto& wall = Chapter1BaseWalls[i];
        AddBox(wall.x, wall.y, wall.w, wall.d, wall.h, concrete, true, 100 + static_cast<int>(i));
    }
    AddBox(4.15f, 30.1f, 1.3f, 2.8f, 1.2f, crates, true, 9);
    // Eastern food store: west entrance and a southeast exit toward the speaker.
    // Continuous perimeter; the west alley (y=24..27) is the sole exit.
    AddBox(0.6f, 1, 40.4f, 0.4f, 2.2f, concrete);
    AddBox(0.6f, 1.4f, 0.4f, 22.6f, 2.2f, concrete);
    AddBox(0.6f, 27, 0.4f, 12, 2.2f, concrete);
    // The authored shelter south wall closes this part of the perimeter itself.
    AddBox(0.6f, 39, 2.7625f, 0.4f, 2.2f, concrete);
    AddBox(11.1375f, 39, 29.8625f, 0.4f, 2.2f, concrete);
    AddBox(40.6f, 29, 0.4f, 10, 2.2f, concrete);
    AddBox(40.6f, 1.4f, 0.4f, 27.6f, 2.2f, concrete);
    AddBox(31, 1.4f, 0.4f, 14.6f, 2.2f, concrete);
    AddBox(31, 20, 0.4f, 8.6f, 1.1f, concrete);
    AddBox(31, 28.6f, 7, 0.4f, 1.1f, concrete);
    auto pile = [&](float x, float y, int columns, int rows, float minimumHeight)
    {
        if (minimumHeight > 2)
        {
            // Tall concealment uses stacked intact crates, never stretched crate geometry.
            for (int row = 0; row < rows; ++row)
            {
                for (int column = 0; column < columns; ++column)
                {
                    const int variation = (row * 7 + column * 11) % 5;
                    const float setback = (row % 3) * 0.08f;
                    const float stackHeight = minimumHeight + (variation - 2) * 0.65f;
                    AddBox(x + column + setback,
                           y + row * 0.9f + (column % 2) * 0.07f,
                           0.96f,
                           0.86f,
                           stackHeight,
                           crates,
                           true,
                           16);
                }
            }
            return;
        }
        for (int row = 0; row < rows; row += 3)
        {
            for (int column = 0; column < columns; column += 3)
            {
                int seed = row * 7 + column * 11;
                float h = minimumHeight + (seed % 4) * 0.28f;
                Color shade = seed % 3 == 0 ? Color(0.31f, 0.39f, 0.34f)
                                            : Color(0.46f, 0.34f + (seed % 3) * 0.03f, 0.23f);
                AddBox(x + column,
                       y + row,
                       static_cast<float>((std::min)(3, columns - column)) - 0.06f,
                       static_cast<float>((std::min)(3, rows - row)) - 0.06f,
                       h,
                       shade,
                       true,
                       9);
            }
        }
    };
    pile(34, 7, 3, 6, 1.0f);
    pile(35, 20, 5, 2, 0.9f);
    pile(32, 26, 4, 2, 1.0f);
    pile(1.5f, 2, 1, 8, 0.9f);
    pile(32, 30, 2, 9, 3.0f);
    pile(34, 35, 3, 4, 2.8f);
    AddBox(1.0f, 24.0f, 0.5f, 3.0f, 1.8f, crates, true, 20);
    // Furniture is kept along the walls, leaving the east doorway and quest targets clear.
    AddBox(4.3f, 36.8f, 1.9f, 1.1f, 0.85f, crates, true, 10);
    AddBox(7, 36.8f, 1.9f, 1.1f, 0.85f, crates, true, 10);
    AddBox(8.3f, 30.8f, 1.7f, 1.0f, 1.05f, crates, true, 11);
    AddBox(8.8f, 32.3f, 0.55f, 0.55f, 1.2f, crates, true, 11);
    AddBox(6.4f, 30.1f, 1.2f, 0.8f, 1.6f, crates, true, 14);
    AddBox(9.4f, 37.2f, 0.9f, 0.9f, 0.3f, crates, true, 12);
    AddBox(12, 29, 0.35f, 2.5f, 1.1f, crates, true, 13);
    AddBox(2, 27.5f, 3, 0.35f, 1.0f, crates, true, 13);
    AddBox(6.2f, 27.5f, 2.4f, 0.35f, 0.9f, crates, true, 13);
    AddBox(12, 36.5f, 0.35f, 2, 1.2f, crates, true, 13);
    AddBox(13.5f, 32, 2.5f, 0.35f, 1.0f, crates, true, 13);
    // Full-proportion barricades flank the doorway instead of filling its opening.
    AddBox(11.6f, 31.5f, 0.4f, 1.5f, 1.0f, crates, true, 13);
    AddBox(11.6f, 35.5f, 0.4f, 1.5f, 1.0f, crates, true, 13);
    m_Creatures.push_back({{19, 4}, {19, 4}, 0, 0, false});
    m_Creatures.push_back({{22, 4}, {22, 4}, 2, 0, false});
    m_Creatures[1].bear = true;
    for (const Box& box : m_Boxes)
    {
        if (box.kind == 14)
            m_WeaponRack = {box.WorldPosition().x + box.w * 0.5f,
                            box.WorldPosition().y + box.d * 0.5f};
        if (box.kind == 20)
            m_Gate = {box.WorldPosition().x + box.w * 0.5f, box.WorldPosition().y + box.d * 0.5f};
    }
    BuildEnclosures();
    // Reuse wilderness tree meshes, with reproducible scattered positions and species.
    std::mt19937 treeRng(71);
    std::uniform_real_distribution<float> scatter(-1.2f, 1.2f);
    for (int i = 0; i < 42; ++i)
    {
        const float t = static_cast<float>((i * 17) % 43) + scatter(treeRng);
        const float offset = 3.5f + (i % 3) * 1.4f + scatter(treeRng);
        const int edge = i % 4;
        const float x = edge == 0 ? -offset : edge == 1 ? 42 + offset : t;
        const float y = edge == 2 ? -offset : edge == 3 ? 40 + offset : t;
        const int species = (treeRng() & 1) ? 18 : 19;
        AddBox(x, y, 1.6f, 1.6f, 3.8f + (i % 3) * 0.4f, concrete, false, species);
    }
    std::mt19937 rng(17);
    std::uniform_real_distribution<float> pos(-10, 52), size(0.25f, 0.75f);
    for (int i = 0; i < 1600; ++i)
    {
        float x = pos(rng), y = pos(rng);
        // Leave circulation corridors sparse. Decorative foliage has no collision.
        bool corridor = (x > 8 && x < 11) || (y > 17 && y < 20) ||
                        (x > 18 && x < 24 && y > 8 && y < 12) || (x > 37 && y > 13);
        bool nearTarget = Distance({x, y}, m_Storage) < 2 || Distance({x, y}, m_Food) < 2 ||
                          Distance({x, y}, m_Supplies) < 2 || Distance({x, y}, m_Rose) < 2 ||
                          Distance({x, y}, m_Speaker) < 2;
        bool pen = x >= m_Observation.left && x <= m_Observation.right && y >= m_Observation.top &&
                   y <= m_Observation.bottom;
        const float plantSize = corridor ? 0.2f : std::round(size(rng) * 8) / 8;
        Plant plant{x, y, plantSize};
        if (!nearTarget && !pen && (!corridor || i % 7 == 0) && PlantClear(plant))
        {
            m_Plants.push_back(std::move(plant));
        }
    }
}

bool Chapter1::Blocked(Vec2 p, float radius, bool enclosedActor) const
{
    ProfileScope profileScope(ProfileMetric::Chapter1Collision);
    if (p.x < 1 || p.y < 1 || p.x > 41 || p.y > 39)
        return true;
    if (!enclosedActor && ReturnBlocked(p))
    {
        return true;
    }
    // Entire pens are inaccessible to the player, including corners and fence seams.
    if (!enclosedActor)
    {
        float dx =
            (std::max)(m_Observation.left - p.x, (std::max)(0.0f, p.x - m_Observation.right));
        float dy =
            (std::max)(m_Observation.top - p.y, (std::max)(0.0f, p.y - m_Observation.bottom));
        if (dx * dx + dy * dy <= radius * radius)
            return true;
    }
    if (!enclosedActor && m_SpeakerSpawned && Distance(p, m_Speaker) < radius + 0.40f)
    {
        return true;
    }
    // Supply crates and the base storage remain solid.
    for (Vec2 target : {m_Storage, m_Food, m_Supplies, m_Rose})
        if (Distance(p, target) < radius + 0.37f)
            return true;
    for (const Box& b : m_Boxes)
    {
        if (!b.IsActive() || !b.solid || (b.kind == 20 && m_BarricadeBroken))
            continue;
        float nearX = (std::max)(b.WorldPosition().x, (std::min)(p.x, b.WorldPosition().x + b.w));
        float nearY = (std::max)(b.WorldPosition().y, (std::min)(p.y, b.WorldPosition().y + b.d));
        float dx = p.x - nearX, dy = p.y - nearY;
        if (dx * dx + dy * dy < radius * radius)
            return true;
    }
    return false;
}

bool Chapter1::ClearLine(Vec2 from, Vec2 to, int ignoreKind) const
{
    ProfileScope profileScope(ProfileMetric::Chapter1LineOfSight);
    // Exact segment/AABB slab intersection prevents interaction through even thin walls.
    for (const Box& box : m_Boxes)
    {
        if (!box.IsActive() || !box.solid || box.kind == ignoreKind ||
            (box.kind == 20 && m_BarricadeBroken))
            continue;
        float low = 0, high = 1;
        const float origin[] = {from.x, from.y}, delta[] = {to.x - from.x, to.y - from.y};
        const float minimum[] = {box.WorldPosition().x, box.WorldPosition().y},
                    maximum[] = {box.WorldPosition().x + box.w, box.WorldPosition().y + box.d};
        bool intersects = true;
        for (int axis = 0; axis < 2; ++axis)
        {
            if (std::abs(delta[axis]) < 0.00001f)
            {
                if (origin[axis] < minimum[axis] || origin[axis] > maximum[axis])
                {
                    intersects = false;
                    break;
                }
            }
            else
            {
                float a = (minimum[axis] - origin[axis]) / delta[axis];
                float b = (maximum[axis] - origin[axis]) / delta[axis];
                if (a > b)
                    std::swap(a, b);
                low = (std::max)(low, a);
                high = (std::min)(high, b);
                if (low > high)
                {
                    intersects = false;
                    break;
                }
            }
        }
        if (intersects)
            return false;
    }
    return true;
}

void Chapter1::Notify(const std::wstring& message)
{
    m_Toast = message;
    m_ToastTime = 6;
    m_Idle = 0;
}

void Chapter1::Update(float dt, const bool* keys)
{
    ProfileScope profileScope(ProfileMetric::Chapter1Update);
    if (Journey().axeEquipped)
    {
        m_EquipHintActive = false;
        m_EquipLearned = true;
    }
    else if (!m_EquipLearned && m_HasAxe && m_Quest == Quest::Leaving && !DialogueActive() &&
             WithinTargetRange(5))
    {
        m_EquipHintActive = true;
    }
    if (!m_Scene.Root().IsActive())
    {
        return;
    }
    m_Time += dt;
    if (m_EntranceTime < 1.2f)
    {
        m_EntranceTime += (std::max)(0.0f, dt);
        m_Moving = false;
        return;
    }
    m_Moving = false;
    if (m_Quest != Quest::Complete)
        m_Elapsed += dt;
    m_ToastTime = (std::max)(0.0f, m_ToastTime - dt);
    m_Idle += dt;
    if (m_Quest == Quest::Breaking)
    {
        m_BreakTime += (std::max)(0.0f, dt);
        m_BarricadeBroken = m_BreakTime >= 0.55f;
        if (!m_BarricadeBroken)
        {
            const float step = (std::min)(1.0f, m_BreakTime / 0.32f);
            m_Player.x = m_DepartureStart.x + (m_Gate.x + 1.2f - m_DepartureStart.x) * step;
            m_Player.y = m_DepartureStart.y + (m_Gate.y - m_DepartureStart.y) * step;
            if (step >= 1)
                m_DepartureStart = m_Player;
        }
        if (m_BarricadeBroken)
        {
            const float t = (std::min)(1.0f, (m_BreakTime - 0.55f) / 1.0f);
            m_Player = {m_DepartureStart.x + (-0.5f - m_DepartureStart.x) * t,
                        m_DepartureStart.y + (25.5f - m_DepartureStart.y) * t};
            m_Moving = true;
            m_Facing = 1;
            m_Walk += dt * 9;
        }
        if (m_BreakTime >= 1.55f)
        {
            m_Quest = Quest::Complete;
            m_DepartureTime = 0;
        }
        UpdateCamera(dt);
        return;
    }
    // Departure is a timed transition, not a physics step. Do not stretch it at low FPS.
    if (m_Quest == Quest::Complete)
    {
        m_DepartureTime += (std::max)(0.0f, dt);
        return;
    }
    dt = (std::max)(0.0f, (std::min)(dt, 0.1f));
    if (DialogueActive())
    {
        // These are the separate, living observation-room creatures.
        m_Scene.Update(dt);
        UpdateCamera(dt);
        return;
    }
    float sx = (keys['d'] ? 1.0f : 0.0f) - (keys['a'] ? 1.0f : 0.0f);
    sx = -sx; // World is mirrored horizontally; retain screen-relative WASD controls.
    float sy = (keys['s'] ? 1.0f : 0.0f) - (keys['w'] ? 1.0f : 0.0f);
    // Inverse of screen x=(worldX-worldY), y=(worldX+worldY)/2.
    float dx = sx + 2 * sy, dy = -sx + 2 * sy;
    float length = std::sqrt(dx * dx + dy * dy);
    if (m_PlayerActor.IsActive() && length > 0)
    {
        dx = dx / length * (2.5f / GroundScale) * dt;
        dy = dy / length * (2.5f / GroundScale) * dt;
        if (m_Player.x > 14)
        {
            m_ReturnReminderShown = false;
        }
        if (m_Player.x > 3)
            m_BoundaryReminderShown = false;
        if (dx < 0 && m_Player.x + dx < 1.5f && m_Player.y > 24 && m_Player.y < 27 &&
            m_Quest != Quest::Leaving && !m_BoundaryReminderShown)
        {
            m_BoundaryReminderShown = true;
            StartDialogue(Dialogue::BoundaryReminder);
            return;
        }
        if (dx < 0 && ReturnBlocked({m_Player.x + dx - 0.15f, m_Player.y}) &&
            !m_ReturnReminderShown)
        {
            m_ReturnReminderShown = true;
            StartDialogue(Dialogue::ReturnReminder);
            return;
        }
        const Vec2 before = m_Player;
        // Substeps prevent crossing narrow colliders on a delayed frame; slide along each axis.
        int steps = (std::max)(1, static_cast<int>(std::ceil(std::sqrt(dx * dx + dy * dy) / 0.1f)));
        for (int i = 0; i < steps; ++i)
        {
            Vec2 next{m_Player.x + dx / steps, m_Player.y};
            if (!Blocked(next))
                m_Player = next;
            next = {m_Player.x, m_Player.y + dy / steps};
            if (!Blocked(next))
                m_Player = next;
        }
        if (Distance(before, m_Player) > 0.001f)
        {
            m_Moved = true;
            if (m_MoveHintActive)
            {
                m_MovePracticeDistance += Distance(before, m_Player) * GroundScale;
                if (m_MovePracticeDistance >= 4.0f)
                {
                    m_MoveHintActive = false;
                }
            }
            m_Moving = true;
            m_Walk += dt * 9;
            m_Facing = std::abs(sy) > std::abs(sx) ? (sy < 0 ? 3 : 0) : (sx < 0 ? 1 : 2);
        }
    }
    m_Scene.Update(dt);
    UpdateStory(dt);
    UpdateCamera(dt);
}

void Chapter1::UpdateCamera(float dt)
{
    Vec2 target = m_Player;
    if (m_Dialogue == Dialogue::Observation)
    {
        m_CameraReturning = true;
        target = {(m_Observation.left + m_Observation.right) * 0.5f,
                  (m_Observation.top + m_Observation.bottom) * 0.5f};
    }
    // Frame-rate-independent easing also runs while dialogue pauses player input.
    const float speed = m_CameraReturning ? 2.5f : 5.0f;
    const float blend = 1 - std::exp(-speed * dt);
    m_Camera.x += (target.x - m_Camera.x) * blend;
    m_Camera.y += (target.y - m_Camera.y) * blend;
    if (m_Dialogue != Dialogue::Observation && Distance(m_Camera, m_Player) < 0.05f)
    {
        m_CameraReturning = false;
    }
}

bool Chapter1::PlantClear(const Plant& plant) const
{
    const Vec2 p{plant.WorldPosition().x, plant.WorldPosition().y};
    // Include the entire leaf canopy, not just its root or the player collider.
    const float radius = plant.size / GroundScale + 0.15f;
    if (p.x + radius > Chapter1BaseFloor.x &&
        p.x - radius < Chapter1BaseFloor.x + Chapter1BaseFloor.w &&
        p.y + radius > Chapter1BaseFloor.y &&
        p.y - radius < Chapter1BaseFloor.y + Chapter1BaseFloor.d)
    {
        return false;
    }
    for (const Box& b : m_Boxes)
    {
        if (p.x + radius >= b.WorldPosition().x && p.x - radius <= b.WorldPosition().x + b.w &&
            p.y + radius >= b.WorldPosition().y && p.y - radius <= b.WorldPosition().y + b.d)
        {
            return false;
        }
    }
    return true;
}

void Chapter1::DrawBaseFloor(Renderer& r)
{
    const auto& floor = Chapter1BaseFloor;
    r.ResourceMesh(floor.name,
                   Project(floor.x, floor.y),
                   floor.w * GroundScale * m_Scale,
                   floor.d * GroundScale * m_Scale,
                   floor.h * m_Scale);
}

Vec2 Chapter1::Project(float x, float y, float z) const
{
    Vec2 p = Renderer::ProjectWorld({m_Camera, m_Width, m_Height, m_Scale, GroundScale}, {x, y}, z);
    if (!m_WorldDrawing)
        p.x = m_Width - p.x;
    return p;
}

void Chapter1::Ground(Renderer& r, float x, float y, float w, float d, Color c)
{
    r.Surface(
        Project(x, y), Project(x + w, y), Project(x + w, y + d), Project(x, y + d), c, 3, w, d);
}

void Chapter1::DrawBox(Renderer& r, const Box& original)
{
    const Vec2 origin = original.WorldPosition();
    Box b(origin.x,
          origin.y,
          original.w,
          original.d,
          original.h,
          original.color,
          original.solid,
          original.kind);
    if (b.kind == 0 || b.kind == 8)
    {
        float weather = 0.94f + 0.06f * std::sin(origin.x * 2.7f + origin.y * 1.9f);
        b.color = Shade(b.color, weather);
    }
    auto projectBox = [&](float x, float y, float height = 0.0f)
    {
        if (b.kind == 9)
        {
            float angle = std::sin(origin.x * 3.1f + origin.y * 1.7f) * 0.055f;
            float cx = origin.x + b.w * 0.5f, cy = origin.y + b.d * 0.5f;
            float dx = (x - cx) * 0.92f, dy = (y - cy) * 0.92f;
            x = cx + dx * std::cos(angle) - dy * std::sin(angle);
            y = cy + dx * std::sin(angle) + dy * std::cos(angle);
        }
        return Project(x, y, height);
    };
    if (b.kind == 18 || b.kind == 19)
    {
        r.ResourceMesh(b.kind == 18 ? "Pine" : "RoundTree",
                       Project(origin.x, origin.y),
                       b.w * GroundScale * m_Scale,
                       b.d * GroundScale * m_Scale,
                       b.h * m_Scale);
        return;
    }
    float z = b.kind == 2 ? 3.1f : 0;
    Vec2 center = projectBox(origin.x + b.w * 0.5f, origin.y + b.d * 0.5f);
    if (center.x < -600 || center.x > m_Width + 600 || center.y < -600 || center.y > m_Height + 600)
        return;
    const unsigned variant = static_cast<unsigned>(origin.x * 11 + origin.y * 7) % 3;
    if (b.kind == 20 && m_BarricadeBroken)
    {
        Vec2 debris = Project(origin.x + b.w, origin.y + b.d * 0.5f);
        for (int i = 0; i < 5; ++i)
            r.Line({debris.x - 18 + i * 7, debris.y - 4 + (i % 2) * 5},
                   {debris.x - 4 + i * 7, debris.y + 8 - (i % 3) * 4},
                   4,
                   {0.4f, 0.28f, 0.17f});
        return;
    }
    const auto* model = ChapterModel(b.kind, b.w, b.d, variant);
    const char* resource = b.kind >= 100 ? Chapter1BaseWalls[b.kind - 100].name
                           : model       ? model->name
                           : b.kind == 1 ? "Crate"
                           : b.kind == 2 ? "Roof"
                                         : nullptr;
    if (model)
    {
        const float scale = (std::min)(b.w / model->w, b.d / model->d);
        const float modelHeight = model->h * scale * GroundScale;
        if (b.kind == 16)
        {
            const int layers = (std::max)(1, static_cast<int>(std::lround(b.h / modelHeight)));
            bool drawn = false;
            for (int layer = 0; layer < layers; ++layer)
            {
                drawn = r.ResourceMesh(resource,
                                       Project(origin.x, origin.y, layer * modelHeight),
                                       model->w * scale * GroundScale * m_Scale,
                                       model->d * scale * GroundScale * m_Scale,
                                       modelHeight * m_Scale) ||
                        drawn;
            }
            if (drawn)
            {
                return;
            }
        }
        else
        {
            // Also preserve proportions for temporary quest-item boxes outside m_Boxes.
            const float fit = (std::min)(scale, b.h / (model->h * GroundScale));
            b.w = model->w * fit;
            b.d = model->d * fit;
            b.h = model->h * fit * GroundScale;
        }
    }
    if (resource && r.ResourceMesh(resource,
                                   Project(origin.x, origin.y, z),
                                   b.w * GroundScale * m_Scale,
                                   b.d * GroundScale * m_Scale,
                                   b.h * m_Scale))
    {
        if (b.kind == 12)
        {
            Vec2 fire =
                Project(b.WorldPosition().x + b.w * 0.5f, b.WorldPosition().y + b.d * 0.5f, 0.15f);
            const float scale = m_Scale / 30;
            r.Surface({fire.x - 13 * scale, fire.y - 32 * scale},
                      {fire.x + 13 * scale, fire.y - 32 * scale},
                      {fire.x + 13 * scale, fire.y + 2 * scale},
                      {fire.x - 13 * scale, fire.y + 2 * scale},
                      {1, 1, 1},
                      8,
                      1,
                      1);
        }
        return;
    }
    if (b.kind == 7)
    {
        // See-through welded mesh, with continuous collision along all four sides.
        bool horizontal = b.w > b.d;
        float ex = origin.x + (horizontal ? b.w : 0), ey = origin.y + (horizontal ? 0 : b.d);
        Color steel{0.38f, 0.48f, 0.46f, 0.9f};
        r.Line(projectBox(origin.x, origin.y), projectBox(origin.x, origin.y, b.h), 3, steel);
        r.Line(projectBox(ex, ey), projectBox(ex, ey, b.h), 3, steel);
        for (int rail = 1; rail <= 3; ++rail)
        {
            float z = rail * b.h / 3;
            r.Line(projectBox(origin.x, origin.y, z), projectBox(ex, ey, z), 1.5f, steel);
        }
        for (int wire = 1; wire < 5; ++wire)
        {
            float t = wire / 5.0f;
            float x = origin.x + (ex - origin.x) * t, y = origin.y + (ey - origin.y) * t;
            r.Line(
                projectBox(x, y, 0.08f), projectBox(x, y, b.h), 0.7f, {0.57f, 0.66f, 0.61f, 0.5f});
        }
        return;
    }
    if (b.kind >= 10 && b.kind <= 14)
    {
        Color wood{0.32f, 0.24f, 0.16f};
        float right = origin.x + b.w, front = origin.y + b.d;
        if (b.kind == 12)
        {
            for (int i = 0; i < 8; ++i)
            {
                float angle = i * 0.785398f;
                Vec2 stone = projectBox(origin.x + b.w * 0.5f + std::cos(angle) * 0.42f,
                                        origin.y + b.d * 0.5f + std::sin(angle) * 0.42f);
                r.Ellipse(stone, 5, 3, {0.32f, 0.33f, 0.29f});
            }
            Vec2 fire = projectBox(origin.x + b.w * 0.5f, origin.y + b.d * 0.5f);
            r.Line({fire.x - 9, fire.y + 2}, {fire.x + 8, fire.y - 2}, 4, wood);
            r.Surface({fire.x - 13, fire.y - 32},
                      {fire.x + 13, fire.y - 32},
                      {fire.x + 13, fire.y + 2},
                      {fire.x - 13, fire.y + 2},
                      {1, 1, 1},
                      8,
                      1,
                      1);
        }
        else if (b.kind == 13)
        {
            for (int i = 0; i < 4; ++i)
            {
                float t = i / 3.0f;
                float x = origin.x + b.w * t, y = origin.y + b.d * t;
                r.Line(projectBox(x, y),
                       projectBox(x + 0.08f, y, b.h + (i % 2) * 0.15f),
                       5,
                       i % 2 == 0 ? wood : Color(0.32f, 0.38f, 0.37f));
            }
            r.Line(projectBox(origin.x, origin.y, 0.3f), projectBox(right, front, b.h), 6, wood);
            r.Line(projectBox(origin.x, origin.y, b.h * 0.75f),
                   projectBox(right, front, 0.45f),
                   4,
                   {0.39f, 0.44f, 0.41f});
        }
        else if (b.kind == 14)
        {
            for (int i = 0; i < 4; ++i)
            {
                Vec2 base = projectBox(origin.x + i * 0.25f, front);
                Vec2 tip = projectBox(origin.x + i * 0.25f + 0.25f, origin.y, 0.8f + i * 0.08f);
                r.Line(base, tip, 3, wood);
                r.Line({tip.x - 5, tip.y}, {tip.x + 5, tip.y - 2}, 4, {0.44f, 0.48f, 0.46f});
            }
        }
        else
        {
            float inset = b.kind == 10 ? 0.16f : 0.0f;
            for (Vec2 foot : {Vec2{origin.x + inset, origin.y + inset},
                              Vec2{right - inset, origin.y + inset},
                              Vec2{right - inset, front - inset},
                              Vec2{origin.x + inset, front - inset}})
            {
                r.Line(projectBox(foot.x, foot.y), projectBox(foot.x, foot.y, b.h), 4, wood);
            }
            r.Surface(projectBox(origin.x, origin.y, b.h),
                      projectBox(right, origin.y, b.h),
                      projectBox(right, front, b.h),
                      projectBox(origin.x, front, b.h),
                      wood,
                      4,
                      b.w,
                      b.d);
            if (b.kind == 10)
            {
                r.Surface(projectBox(origin.x + 0.1f, origin.y + 0.1f, b.h + 0.08f),
                          projectBox(right - 0.1f, origin.y + 0.1f, b.h + 0.08f),
                          projectBox(right - 0.1f, front - 0.1f, b.h + 0.08f),
                          projectBox(origin.x + 0.1f, front - 0.1f, b.h + 0.08f),
                          {0.40f, 0.45f, 0.32f},
                          5,
                          2,
                          1);
                Vec2 pillow = projectBox(origin.x + 0.4f, origin.y + b.d * 0.5f, b.h + 0.14f);
                r.Ellipse(pillow, 10, 5, {0.65f, 0.61f, 0.47f});
            }
            else if (b.w < 1)
            {
                r.Line(projectBox(origin.x, origin.y, b.h),
                       projectBox(origin.x, origin.y, b.h + 0.5f),
                       4,
                       wood);
                r.Line(projectBox(right, origin.y, b.h),
                       projectBox(right, origin.y, b.h + 0.5f),
                       4,
                       wood);
                r.Line(projectBox(origin.x, origin.y, b.h + 0.5f),
                       projectBox(right, origin.y, b.h + 0.5f),
                       5,
                       wood);
            }
            else
            {
                Vec2 cup = projectBox(origin.x + 0.5f, origin.y + 0.5f, b.h);
                r.Rect(cup.x, cup.y - 6, 5, 6, {0.55f, 0.53f, 0.42f});
            }
        }
        return;
    }
    Vec2 a = projectBox(origin.x, origin.y, z), bb = projectBox(origin.x + b.w, origin.y, z);
    Vec2 c = projectBox(origin.x + b.w, origin.y + b.d, z),
         d = projectBox(origin.x, origin.y + b.d, z);
    Vec2 at = projectBox(origin.x, origin.y, z + b.h),
         bt = projectBox(origin.x + b.w, origin.y, z + b.h);
    Vec2 ct = projectBox(origin.x + b.w, origin.y + b.d, z + b.h),
         dt = projectBox(origin.x, origin.y + b.d, z + b.h);
    int material = b.kind == 4 || b.kind >= 9 ? 4 : (b.kind == 8 ? 1 : (b.kind >= 2 ? 2 : 1));
    r.Surface(bb, c, ct, bt, Shade(b.color, 0.70f), material, b.d, b.h);
    r.Surface(c, d, dt, ct, Shade(b.color, 0.9f), material, b.w, b.h);
    r.Surface(at, bt, ct, dt, Shade(b.color, 1.16f), material, b.w, b.d);
    if (b.kind == 0 && b.h > 1.8f && b.w > 0.8f && b.d < 0.5f)
    {
        // Broken glazing inset into modular wall panels hints at the former future city.
        r.Surface(projectBox(origin.x + 0.12f, origin.y + b.d + 0.01f, 0.85f),
                  projectBox(origin.x + b.w - 0.12f, origin.y + b.d + 0.01f, 0.85f),
                  projectBox(origin.x + b.w - 0.12f, origin.y + b.d + 0.01f, 1.75f),
                  projectBox(origin.x + 0.12f, origin.y + b.d + 0.01f, 1.75f),
                  {0.12f, 0.23f, 0.24f, b.color.a},
                  6,
                  1,
                  1);
    }
    if (b.kind == 8)
    {
        for (int face = 0; face < 2; ++face)
        {
            float length = face == 0 ? b.w : b.d;
            auto wallPoint = [&](float along, float height)
            {
                return face == 0 ? projectBox(origin.x + along, origin.y + b.d + 0.01f, height)
                                 : projectBox(origin.x + b.w + 0.01f, origin.y + along, height);
            };
            for (float offset = 0.8f; offset < length - 1; offset += 1.9f)
            {
                float bottom = b.h * 0.42f;
                Vec2 a = wallPoint(offset, bottom), c = wallPoint(offset + 0.9f, bottom + 1.2f);
                Vec2 bb = wallPoint(offset + 0.9f, bottom), d = wallPoint(offset, bottom + 1.2f);
                r.Quad(a, bb, c, d, {0.07f, 0.13f, 0.13f});
                r.Triangle(a, bb, wallPoint(offset + 0.6f, bottom + 0.55f), {0.32f, 0.44f, 0.42f});
                r.Line(d, c, 2, {0.46f, 0.49f, 0.42f});
                r.Line(wallPoint(offset + 0.25f, bottom + 1.2f),
                       wallPoint(offset + 0.35f, bottom + 0.8f),
                       1,
                       {0.68f, 0.72f, 0.63f});
                for (int leaf = 0; leaf < 6; ++leaf)
                {
                    Vec2 vine = wallPoint(offset + 1.1f + std::sin(leaf * 1.3f) * 0.08f,
                                          bottom + 1.3f - leaf * 0.25f);
                    r.Ellipse(vine, 4, 2.5f, {0.20f, 0.34f, 0.17f});
                }
            }
        }
    }
    if (b.kind == 9)
    {
        for (float tier = 0.7f; tier < b.h; tier += 0.75f)
        {
            r.Line(projectBox(origin.x, origin.y + b.d, tier),
                   projectBox(origin.x + b.w, origin.y + b.d, tier),
                   2,
                   {0.19f, 0.19f, 0.14f});
            r.Line(projectBox(origin.x + b.w, origin.y, tier),
                   projectBox(origin.x + b.w, origin.y + b.d, tier),
                   2,
                   {0.19f, 0.19f, 0.14f});
        }
        r.Line(projectBox(origin.x + 0.1f, origin.y + b.d, 0.15f),
               projectBox(origin.x + b.w - 0.1f, origin.y + b.d, b.h - 0.1f),
               3,
               {0.57f, 0.45f, 0.29f});
        Vec2 label = projectBox(origin.x + b.w * 0.4f, origin.y + b.d + 0.01f, b.h * 0.6f);
        r.Quad(label,
               {label.x + 7, label.y + 2},
               {label.x + 6, label.y + 7},
               {label.x - 1, label.y + 5},
               {0.62f, 0.58f, 0.42f});
    }
    if (b.kind == 3)
    {
        r.Surface(projectBox(origin.x + 0.1f, origin.y + b.d + 0.01f, 0.7f),
                  projectBox(origin.x + b.w - 0.1f, origin.y + b.d + 0.01f, 0.7f),
                  projectBox(origin.x + b.w - 0.1f, origin.y + b.d + 0.01f, 1.5f),
                  projectBox(origin.x + 0.1f, origin.y + b.d + 0.01f, 1.5f),
                  {0.08f, 0.22f, 0.23f, b.color.a},
                  2,
                  1,
                  1);
        Vec2 led = projectBox(origin.x + 0.3f, origin.y + b.d + 0.02f, 1.25f);
        r.Line(led, {led.x + 9, led.y + 4}, 2, {0.46f, 1.05f, 0.89f, b.color.a});
        for (int vent = 0; vent < 4; ++vent)
        {
            Vec2 p = projectBox(origin.x + 0.1f, origin.y + b.d + 0.02f, 0.2f + vent * 0.1f);
            r.Line(p, {p.x + 10, p.y + 5}, 1, {0.1f, 0.14f, 0.14f, b.color.a});
        }
    }
    r.Line(dt, ct, 1, {0.7f, 0.73f, 0.6f, b.color.a * 0.3f});
    if (b.h > 1 && (b.kind == 0 || b.kind == 8))
    {
        Vec2 crack{ct.x - 3, ct.y + 12};
        r.Line(crack, {crack.x - 5, crack.y + 13}, 1, Shade(b.color, 0.55f));
        // Hanging vines on broken masonry.
        for (int i = 0; i < 3; ++i)
        {
            float t = (i + 1) * 0.24f;
            Vec2 vine{dt.x + (ct.x - dt.x) * t, dt.y + (ct.y - dt.y) * t};
            r.Line(vine, {vine.x - 3, vine.y + 16 + i * 4}, 2, {0.18f, 0.32f, 0.19f, b.color.a});
            r.Ellipse({vine.x - 3, vine.y + 10}, 4, 2, {0.28f, 0.43f, 0.24f, b.color.a});
        }
    }
    if (b.kind == 1)
    {
        Vec2 light = projectBox(origin.x, origin.y, b.h);
        r.Ellipse(light, 18, 18, {1, 0.74f, 0.32f, 0.07f});
        r.Rect(light.x - 3, light.y - 5, 6, 10, {1.9f, 1.4f, 0.65f});
    }
}

void Chapter1::DrawPlant(Renderer& r, const Plant& plant)
{
    Vec2 p = Project(plant.WorldPosition().x, plant.WorldPosition().y);
    if (p.x < -70 || p.x > m_Width + 70 || p.y < -70 || p.y > m_Height + 70)
        return;
    float s = plant.size * m_Scale;
    Vec2 avatar = Project(m_Player.x, m_Player.y, 0.6f);
    float alpha =
        (p.y > avatar.y && std::abs(p.x - avatar.x) < 24 && p.y - avatar.y < 45) ? 0.25f : 1.0f;
    const float half = plant.size / (2 * GroundScale);
    if (r.ResourceMesh("Grass",
                       Project(plant.WorldPosition().x - half, plant.WorldPosition().y - half),
                       s,
                       s,
                       s,
                       -1,
                       0,
                       {1, 1, 1, alpha}))
    {
        return;
    }
    r.Ellipse(p, s * 0.7f, s * 0.22f, {0.04f, 0.1f, 0.06f, 0.18f});
    for (int i = 0; i < 5; ++i)
    {
        float angle = i * 1.3f + plant.WorldPosition().x;
        float dx =
            std::cos(angle) * s * 0.65f +
            std::sin(m_Time * 1.4f + plant.WorldPosition().x + plant.WorldPosition().y) * s * 0.13f;
        float dy = -s * (0.55f + 0.25f * std::sin(angle));
        r.Triangle({p.x - 2, p.y},
                   {p.x + dx, p.y + dy},
                   {p.x + 3, p.y - 4},
                   {0.18f + i * 0.018f, 0.31f + i * 0.025f, 0.17f + i * 0.012f, alpha});
    }
}

void Chapter1::Person(Renderer& r, Vec2 position, bool player)
{
    Vec2 p = Project(position.x, position.y);
    const float scale = m_Scale / 30;
    r.Ellipse({p.x + 1, p.y + 2}, 9 * scale, 3.5f * scale, {0.015f, 0.025f, 0.02f, 0.28f});
    r.Character(p,
                scale * 0.76f,
                player ? m_Facing : 0,
                player && m_Moving ? 1 + static_cast<int>(m_Walk) % 7 : 0,
                !player);
    if (player && m_Quest == Quest::Breaking && !m_BarricadeBroken)
    {
        // The world pass mirrors X. Keep the blade below the shaft on impact.
        const float t = (std::min)(1.0f, m_BreakTime / 0.5f);
        const float angle = -1.54f + 1.40f * t * t;
        Vec2 grip{p.x - 10 * scale, p.y - (38 - 9 * t) * scale};
        auto point = [&](float length, float side)
        {
            return Vec2{grip.x - scale * (length * std::cos(angle) - side * std::sin(angle)),
                        grip.y + scale * (length * std::sin(angle) + side * std::cos(angle))};
        };
        r.Line(point(-5, 0), point(37, 0), 5 * scale, {0.46f, 0.27f, 0.13f});
        r.Line(point(-4, -1), point(37, -1), 2 * scale, {0.72f, 0.48f, 0.23f});
        r.Quad(point(28, -4), point(36, -4), point(40, 12), point(25, 12), {0.43f, 0.49f, 0.51f});
        r.Quad(point(25, 12), point(40, 12), point(39, 15), point(26, 15), {0.85f, 0.88f, 0.84f});
    }
}

void Chapter1::Draw(Renderer& r, int width, int height)
{
    ProfileScope profileScope(ProfileMetric::Chapter1Render);
    m_Width = width;
    m_Height = height;
    m_Scale = 30 * (std::min)(1.35f, (std::max)(0.75f, height / 800.0f));
    m_SpeakerActor.SetVisible(m_SpeakerSpawned);
    m_WorldDrawing = true;
    r.SetWorldMirrored(true);
    r.DrawScene(
        m_Scene, {m_Camera, width, height, m_Scale, GroundScale}, m_Time, SceneOrdering::Footprint);
}

void Chapter1::DrawEffects(Renderer& r)
{
    // Soft edge shade leaves the central gameplay area readable.
    for (int i = 0; i < 12; ++i)
    {
        float f = static_cast<float>(i);
        r.Rect(
            f * 3, 0, 3, static_cast<float>(m_Height), {0.02f, 0.06f, 0.04f, 0.18f - f * 0.012f});
        r.Rect(m_Width - (f + 1) * 3,
               0,
               3,
               static_cast<float>(m_Height),
               {0.02f, 0.06f, 0.04f, 0.18f - f * 0.012f});
    }
    DrawAtmosphere(r);
}

void Chapter1::DrawUI(Renderer& r)
{
    ProfileScope profileScope(ProfileMetric::Chapter1UI);
    r.SetWorldMirrored(false);
    m_WorldDrawing = false;
    if (DrawStoryUI(r) || m_Quest == Quest::NotAccepted)
    {
        return;
    }
    DrawMinimap(r);
    DrawObjectiveMarkers(r, true);
    if (m_EntranceTime >= 1.2f)
    {
        int target = Target();
        Vec2 player = Project(m_Player.x, m_Player.y);
        float scale = m_Scale / 30;
        if (target >= 0)
        {
            Vec2 position = TargetPosition(target);
            Vec2 p = Project(position.x, position.y);
            if (target == 5 || target == 6)
            {
                for (const Box& box : m_Boxes)
                    if (box.kind == (target == 5 ? 20 : 14))
                        p.y -= box.h * m_Scale + 18;
            }
            else
                p.y -= (target == 3 ? 92 : target == 4 ? 46 : 48) * scale;
            if (m_InventoryUnlocked && !m_InventoryLearned && std::abs(p.x - player.x) < 34 &&
                std::abs(p.y - (player.y - 94 * scale)) < 36)
            {
                p.x += 38;
            }
            DrawKeyIcon(r, p, L"F");
        }
        if (m_InventoryUnlocked && !m_InventoryLearned && !m_EquipHintActive)
        {
            DrawKeyIcon(r, {player.x, player.y - 94 * scale}, L"E");
        }
    }
    if (m_EquipHintActive && !Journey().axeEquipped)
    {
        Vec2 p = Project(m_Player.x, m_Player.y);
        p.y -= 108 * m_Scale / 30;
        DrawKeyIcon(r, {p.x - 20, p.y}, L"E");
        DrawCursorGuide(r, {p.x + 18, p.y - 14});
    }
    if (m_MoveHintActive)
    {
        const Vec2 player = Project(m_Player.x, m_Player.y);
        const float centerX = player.x;
        const float bottomRowY = player.y - 94 * (m_Scale / 30);
        DrawKeyIcon(r, {centerX, bottomRowY - 36}, L"W");
        DrawKeyIcon(r, {centerX - 36, bottomRowY}, L"A");
        DrawKeyIcon(r, {centerX, bottomRowY}, L"S");
        DrawKeyIcon(r, {centerX + 36, bottomRowY}, L"D");
    }
}

void Chapter1::DrawTerrain(Renderer& r)
{
    ProfileScope profileScope(ProfileMetric::Chapter1Terrain);
    if (m_WarmedScale != m_Scale)
    {
        // Prepare static projections during the opening fade, not when leaving the shelter.
        const Vec2 hidden{-100000, -100000};
        for (const Box& box : m_Boxes)
        {
            for (unsigned variant = 0; variant < (box.kind == 16 ? 3u : 1u); ++variant)
            {
                const auto* model = ChapterModel(box.kind, box.w, box.d, variant);
                if (model)
                {
                    const float scale = (std::min)(box.w / model->w, box.d / model->d);
                    r.ResourceMesh(model->name,
                                   hidden,
                                   model->w * scale * GroundScale * m_Scale,
                                   model->d * scale * GroundScale * m_Scale,
                                   model->h * scale * GroundScale * m_Scale);
                }
                else if (box.kind == 18 || box.kind == 19)
                    r.ResourceMesh(box.kind == 18 ? "Pine" : "RoundTree",
                                   hidden,
                                   box.w * GroundScale * m_Scale,
                                   box.d * GroundScale * m_Scale,
                                   box.h * m_Scale);
                else if (box.kind >= 100)
                    r.ResourceMesh(Chapter1BaseWalls[box.kind - 100].name,
                                   hidden,
                                   box.w * GroundScale * m_Scale,
                                   box.d * GroundScale * m_Scale,
                                   box.h * m_Scale);
            }
        }
        for (float size : {0.2f, 0.25f, 0.375f, 0.5f, 0.625f, 0.75f})
            r.ResourceMesh("Grass", hidden, size * m_Scale, size * m_Scale, size * m_Scale);
        m_WarmedScale = m_Scale;
    }

    // Muted paving, moss seams and floor slabs establish the abandoned garden district.
    for (int y = -14; y < 54; ++y)
        for (int x = -14; x < 56; ++x)
        {
            Vec2 p = Project(static_cast<float>(x), static_cast<float>(y));
            if (p.x < -80 || p.x > m_Width + 80 || p.y < -80 || p.y > m_Height + 100)
                continue;
            float variation = ((x * 17 + y * 31) % 11) * 0.006f;
            bool path = (x >= 8 && x <= 10 && y >= 5 && y <= 35) ||
                        (x >= 8 && x <= 40 && y >= 17 && y <= 19);
            int debrisSeed = (x * 37 + y * 19 + x * y * 3) % 101;
            path = (path && debrisSeed % 7 != 0) || (!path && debrisSeed % 19 == 0);
            Color c = path ? Color(0.34f + variation, 0.37f + variation, 0.31f + variation)
                           : Color(0.20f + variation, 0.27f + variation, 0.20f + variation);
            if (x >= 2 && x <= 9 && y >= 30 && y <= 37)
            {
                c = {0.39f + variation, 0.36f + variation, 0.27f};
            }
            else if (x >= 32 && x <= 39 && y >= 2 && y <= 27)
            {
                c = {0.31f + variation, 0.36f + variation, 0.31f};
            }
            // Cover the whole tile so clear-color gaps cannot form dark outlines.
            Ground(r, static_cast<float>(x), static_cast<float>(y), 1, 1, c);
            if (debrisSeed % 9 == 0)
            {
                r.Quad(Project(x + 0.18f, y + 0.25f),
                       Project(x + 0.7f, y + 0.15f),
                       Project(x + 0.85f, y + 0.65f),
                       Project(x + 0.35f, y + 0.8f),
                       {0.22f, 0.23f, 0.17f, 0.25f});
            }
            if (debrisSeed % 11 == 0)
            {
                r.Line(Project(x + 0.1f, y + 0.25f),
                       Project(x + 0.5f, y + 0.6f),
                       1,
                       {0.10f, 0.14f, 0.12f});
                r.Line(Project(x + 0.5f, y + 0.6f),
                       Project(x + 0.8f, y + 0.55f),
                       1,
                       {0.10f, 0.14f, 0.12f});
            }
            if (debrisSeed % 13 == 0)
            {
                Vec2 scrap = Project(x + 0.6f, y + 0.4f);
                r.Ellipse(scrap, m_Scale * 0.12f, m_Scale * 0.07f, {0.38f, 0.37f, 0.30f});
                r.Line(
                    {scrap.x + 3, scrap.y}, {scrap.x + 8, scrap.y - 3}, 2, {0.48f, 0.40f, 0.29f});
            }
        }
    DrawBaseFloor(r);
}

void Chapter1::DrawPlacedObject(Renderer& r, int type)
{
    if (type == 2)
    {
        Person(r, m_PlayerActor.WorldPosition(), true);
    }
    else if (type == 3)
    {
        const Vec2 storage = m_StorageActor.WorldPosition();
        DrawBox(r,
                {storage.x - 0.4f,
                 storage.y - 0.35f,
                 0.8f,
                 0.7f,
                 0.7f,
                 {0.53f, 0.43f, 0.24f},
                 false,
                 4});
    }
    else
    {
        const bool food = type == 4;
        Vec2 p = food ? m_FoodActor.WorldPosition() : m_SuppliesActor.WorldPosition();
        Color crate = food ? Color(0.61f, 0.43f, 0.21f) : Color(0.32f, 0.5f, 0.48f);
        DrawBox(r, {p.x - 0.4f, p.y - 0.35f, 0.8f, 0.7f, 0.5f, crate, false, 4});
    }
}

void Chapter1::InitializeScene()
{
    Actor& presentation = m_Scene.Root().CreateChild<Actor>("Presentation");
    auto addPass = [&presentation](const char* name, ActorLayer layer, Actor::DrawFunction draw)
    {
        Actor& actor = presentation.CreateChild<Actor>(name);
        actor.SetDraw(layer, std::move(draw));
    };
    addPass("Terrain",
            ActorLayer::Ground,
            [this](const Actor&, Renderer& r)
            {
                DrawTerrain(r);
            });
    addPass("Shadows",
            ActorLayer::Shadows,
            [this](const Actor&, Renderer& r)
            {
                DrawShadows(r);
            });
    addPass("Objectives",
            ActorLayer::GroundEffects,
            [this](const Actor&, Renderer& r)
            {
                DrawObjectiveMarkers(r, false);
                r.Ellipse(Project(4, 32), 120, 55, {1, 0.77f, 0.32f, 0.055f});
            });
    addPass("Atmosphere",
            ActorLayer::Effects,
            [this](const Actor&, Renderer& r)
            {
                DrawEffects(r);
            });
    addPass("Hud",
            ActorLayer::Hud,
            [this](const Actor&, Renderer& r)
            {
                DrawUI(r);
            });
    addPass("EntranceFade",
            ActorLayer::Overlay,
            [this](const Actor&, Renderer& r)
            {
                if (m_EntranceTime < 1.2f)
                {
                    r.Rect(0,
                           0,
                           static_cast<float>(m_Width),
                           static_cast<float>(m_Height),
                           {0, 0, 0, 1 - m_EntranceTime / 1.2f});
                }
            });
    m_Boxes.SetInitializer(
        [this](Box& box)
        {
            box.SetDraw(ActorLayer::World,
                        [this](const Actor& actor, Renderer& r)
                        {
                            DrawBox(r, static_cast<const Box&>(actor));
                        });
        });
    m_Plants.SetInitializer(
        [this](Plant& plant)
        {
            plant.SetDraw(ActorLayer::World,
                          [this](const Actor& actor, Renderer& r)
                          {
                              DrawPlant(r, static_cast<const Plant&>(actor));
                          });
        });
    m_Creatures.SetUpdate(
        [this](Actor&, float dt)
        {
            UpdateCreatures(dt);
        });
    m_Creatures.SetInitializer(
        [this](Creature& creature)
        {
            creature.SetDraw(ActorLayer::World,
                             [this](const Actor& actor, Renderer& r)
                             {
                                 DrawCreature(r, static_cast<const Creature&>(actor));
                             });
        });
    m_PlayerActor.SetDraw(ActorLayer::World,
                          [this](const Actor&, Renderer& r)
                          {
                              DrawPlacedObject(r, 2);
                          });
    m_StorageActor.SetDraw(ActorLayer::World,
                           [this](const Actor&, Renderer& r)
                           {
                               DrawPlacedObject(r, 3);
                           });
    m_FoodActor.SetDraw(ActorLayer::World,
                        [this](const Actor&, Renderer& r)
                        {
                            DrawPlacedObject(r, 4);
                        });
    m_SuppliesActor.SetDraw(ActorLayer::World,
                            [this](const Actor&, Renderer& r)
                            {
                                DrawPlacedObject(r, 5);
                            });
    m_RoseActor.SetDraw(ActorLayer::World,
                        [this](const Actor&, Renderer& r)
                        {
                            DrawRose(r);
                        });
    m_SpeakerActor.SetDraw(ActorLayer::World,
                           [this](const Actor&, Renderer& r)
                           {
                               DrawSpeaker(r);
                           });
    m_SpeakerActor.SetVisible(false);
}
