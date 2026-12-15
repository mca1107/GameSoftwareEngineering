#pragma once
#include "WorldMap.h"

struct StaminaState
{
    float value = 100;
    bool exhausted = false;

    bool CanSprint() const
    {
        return !exhausted && value > 0;
    }

    void Update(float dt, bool running)
    {
        value = (std::max)(0.0f, (std::min)(100.0f, value + dt * (running ? -18.0f : 12.0f)));
        if (value <= 0)
        {
            exhausted = true;
        }
        // Avoid flickering between walking and sprinting while Shift stays held.
        if (exhausted && value >= 25)
        {
            exhausted = false;
        }
    }
};

class QuestJournal
{
public:
    int tracked = 0;
    int scroll = 0;
    bool guidance = false;

    bool Accepted(int id) const
    {
        return id == 1   ? SharedWorldMap().forestQuest > 0
               : id == 2 ? SharedWorldMap().rescueQuest > 0
                         : id == 0 && (SharedWorldMap().trailQuest || SharedWorldMap().bridgeQuest);
    }

    bool Done(int id) const
    {
        return id == 1   ? SharedWorldMap().forestQuest == 2
               : id == 2 ? SharedWorldMap().rescueQuest == 3
                         : id == 0 && SharedWorldMap().trailFinished;
    }

    void Refresh()
    {
        if (!Accepted(tracked) || Done(tracked))
            for (int id = 0; id < 3; ++id)
                if (Accepted(id) && !Done(id))
                {
                    tracked = id;
                    break;
                }
        scroll = (std::max)(0, (std::min)(scroll, int(Others().size()) - 3));
    }

    const wchar_t* Title(int id) const
    {
        if (id == 1)
            return L"솔그늘 마을 주변의 크리처 사냥하기";
        if (id == 2)
            return L"물버들 마을 근처에서 어린아이 찾기";
        return SharedWorldMap().bridgeQuest && !SharedWorldMap().bridgeRepaired ? L"다리 수리하기" : L"지도의 길을 따라가기";
    }

    const wchar_t* Description(int id) const
    {
        if (id == 1)
            return L"음식을 구하러 나갈 수 있도록 솔그늘 마을 주변의 크리처를 사냥하고 청년에게 "
                   L"돌아가자.";
        if (id == 2)
            return L"마을 근처 폐허에서 레오를 찾아 할아버지에게 안전하게 데려가자.";
        if (SharedWorldMap().bridgeRepaired)
            return L"다리를 수리했다. 강을 건너 지도에 그려진 길을 따라가 보자.";
        if (!SharedWorldMap().bridgeQuest)
        {
            return L"거점을 나왔다. 지도에 그려진 길을 따라가 보자.";
        }
        return L"거점을 나오고 지도를 따라가 보기로 했다. 하지만 다리가 끊겨서 지나갈 수 없다. "
               L"주변에서 다리를 수리할 재료를 찾아 다리를 고치자.";
    }

    std::wstring Condition(int id) const
    {
        const auto& map = SharedWorldMap();
        if (id == 1)
            return Done(id)                ? L"완료"
                   : map.forestKills >= 10 ? L"솔그늘 마을 주민에게 돌아가기"
                                           : L"크리처 " + std::to_wstring(map.forestKills) + L"/10";
        if (id == 2)
            return Done(id)               ? L"완료"
                   : map.rescueQuest == 2 ? L"레오를 데리고 할아버지에게 돌아가기"
                                          : L"폐허에서 레오를 찾아 말 걸기";
        if (map.bridgeRepaired)
            return Done(id) ? L"완료" : L"수리한 다리를 건너기";
        if (!map.bridgeQuest)
        {
            return L"지도에 표시된 길을 따라 이동하기";
        }
        if (map.timber >= 3 && map.rope >= 2)
        {
            return map.bridgeBossDefeated ? L"다리로 이동해 수리하기"
                                          : L"다리 앞의 거대 크리처 처치하기";
        }
        return L"통나무 " + std::to_wstring(map.timber) + L"/3 · 로프 " +
               std::to_wstring(map.rope) + L"/2";
    }

    std::vector<int> Others() const
    {
        std::vector<int> result;
        for (int id = 0; id < 3; ++id)
        {
            if (Accepted(id) && id != tracked && !Done(id))
            {
                result.push_back(id);
            }
        }
        return result;
    }

    static float Scale(int width, int height)
    {
        return (std::max)(1.0f, (std::min)(HudScale, (std::min)(width / 1008.f, height / 668.f)));
    }

    struct Layout
    {
        float x, y, w, h, right, listY, card;

        Layout(int width, int height)
        {
            w = (std::min)(960.0f, width - 48.0f);
            h = (std::min)(620.0f, height - 48.0f);
            x = (width - w) / 2;
            y = (height - h) / 2;
            right = x + w * 0.53f;
            listY = y + 64;
            card = (h - 112) / 3;
        }
    };

    void Mouse(int width, int height, int x, int y, int button)
    {
        Refresh();
        const float scale = Scale(width, height);
        x = int(x / scale);
        y = int(y / scale);
        Layout l(int(width / scale), int(height / scale));
        if (l.card <= 0 || x < l.right || x > l.x + l.w - 24 || y < l.listY || y > l.y + l.h - 38)
        {
            return;
        }
        auto list = Others();
        if (button == 3 || button == 4)
        {
            scroll += button == 3 ? -1 : 1;
            Refresh();
        }
        else if (button == 0)
        {
            int row = int((y - l.listY) / l.card);
            float top = l.listY + row * l.card;
            if (row < 3 && scroll + row < int(list.size()) && x >= l.x + l.w - 112 &&
                y >= top + 20 && y <= top + 55)
            {
                tracked = list[scroll + row];
                scroll = 0;
            }
        }
    }

    void Draw(Renderer& r, int width, int height)
    {
        Refresh();
        const float scale = Scale(width, height);
        Layout l(int(width / scale), int(height / scale));
        const Color background{0.19f, 0.22f, 0.34f}, border{0.59f, 0.63f, 0.79f};
        r.Rect(0, 0, float(width), float(height), {0.01f, 0.02f, 0.015f, 0.8f});
        r.SetUiTransform({}, scale, scale);
        r.Rect(l.x - 2, l.y - 2, l.w + 4, l.h + 4, border);
        r.Rect(l.x, l.y, l.w, l.h, background);
        r.Text(l.x + 24, l.y + 22, L"진행 중인 퀘스트", {0.97f, 0.84f, 0.55f}, 0.9f);
        r.Text(l.right, l.y + 22, L"수락한 퀘스트", {0.97f, 0.84f, 0.55f}, 0.9f);
        float leftWidth = l.w * 0.48f - 32;
        r.Rect(l.x + 20, l.listY, leftWidth, l.h - 112, {0.085f, 0.10f, 0.17f});
        auto paragraph =
            [&](float x, float y, float w, const std::wstring& text, float size, float room)
        {
            room = (std::max)(1.0f, room);
            auto rows = r.WrapText(text, w, size);
            while (size > 0.4f && rows.size() * size * 27 > room)
            {
                size -= 0.05f;
                rows = r.WrapText(text, w, size);
            }
            if (!rows.empty())
                size = (std::min)(size, room / (27.0f * rows.size()));
            for (size_t i = 0; i < rows.size(); ++i)
                r.Text(x, y + i * 27 * size, rows[i], Color(), size);
        };
        if (Accepted(tracked))
        {
            paragraph(l.x + 36, l.listY + 24, leftWidth - 32, Title(tracked), 1, 66);
            paragraph(l.x + 36,
                      l.listY + 95,
                      leftWidth - 32,
                      Description(tracked),
                      0.8f,
                      (l.h - 112) * 0.7f - 100);
            paragraph(l.x + 36,
                      l.listY + (l.h - 112) * 0.7f,
                      leftWidth - 32,
                      Condition(tracked),
                      0.75f,
                      (l.h - 112) * 0.28f);
        }
        else
        {
            paragraph(
                l.x + 36, l.listY + 24, leftWidth - 32, L"수락한 퀘스트가 없습니다.", 0.8f, 70);
        }
        auto list = Others();
        for (int row = 0; row < 3 && row + scroll < int(list.size()); ++row)
        {
            int id = list[row + scroll];
            float top = l.listY + row * l.card;
            r.Rect(l.right, top, l.x + l.w - 24 - l.right, l.card - 12, {0.085f, 0.10f, 0.17f});
            paragraph(l.right + 14, top + 9, l.x + l.w - 140 - l.right, Title(id), 0.75f, 48);
            paragraph(l.right + 14,
                      top + 58,
                      l.x + l.w - 56 - l.right,
                      Condition(id),
                      0.65f,
                      l.card - 74);
            r.Rect(l.x + l.w - 112, top + 20, 74, 35, {0.38f, 0.43f, 0.29f});
            r.Text(l.x + l.w - 75, top + 37.5f, L"추적", Color(), 0.8f, true, true);
        }
        r.Text(l.x + 24, l.y + l.h - 28, L"Q 닫기", Color(), 0.7f);
        r.Text(l.right, l.y + l.h - 28, L"목록 위에서 마우스 휠로 이동", Color(), 0.65f);
        r.SetUiTransform();
    }
};
