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
        return id >= 0 && id < 5 && SharedWorldMap().bridgeQuest;
    }

    bool Done(int id) const
    {
        const auto& map = SharedWorldMap();
        return id == 0  ? map.bridgeRepaired
               : id < 4 ? map.rewards[id - 1]
                        : map.rewards[3] && map.rewards[4];
    }

    void Refresh()
    {
        if (tracked != 0 && Done(tracked))
        {
            tracked = 0;
        }
        scroll = (std::max)(0, (std::min)(scroll, int(Others().size()) - 3));
    }

    const wchar_t* Title(int id) const
    {
        static const wchar_t* names[] = {L"다리 수리하기",
                                         L"솔그늘 마을의 도움",
                                         L"물버들 마을의 도움",
                                         L"폐허에서 로프 찾기",
                                         L"주변 숲에서 통나무 찾기"};
        return names[id];
    }

    const wchar_t* Description(int id) const
    {
        static const wchar_t* descriptions[] = {
            L"챕터 2로 향하는 다리가 끊어졌다. 마을과 폐허, 주변 숲에서 재료를 모아 다리를 "
            L"수리하자.",
            L"솔그늘 마을의 주민에게 다리 수리에 쓸 통나무를 얻을 수 있다.",
            L"물버들 마을의 주민에게 다리 수리에 쓸 로프를 얻을 수 있다.",
            L"폐허에 남아 있는 물자에서 사용할 수 있는 로프를 찾아보자.",
            L"주변 숲에 떨어져 있는 통나무 두 개를 찾아 모으자."};
        return descriptions[id];
    }

    std::wstring Condition(int id) const
    {
        const auto& map = SharedWorldMap();
        if (Done(id))
        {
            return L"완료";
        }
        if (id == 0)
        {
            return L"통나무 " + std::to_wstring(map.timber) + L" / 3  ·  로프 " +
                   std::to_wstring(map.rope) + L" / 2\n재료를 모아 다리에서 F로 수리";
        }
        if (id == 4)
        {
            return L"통나무 " + std::to_wstring(int(map.rewards[3]) + int(map.rewards[4])) +
                   L" / 2";
        }
        return id == 1   ? L"주민에게 통나무 1개 받기"
               : id == 2 ? L"주민에게 로프 1개 받기"
                         : L"폐허에서 로프 1개 얻기";
    }

    std::vector<int> Others() const
    {
        std::vector<int> result;
        for (int id = 0; id < 5; ++id)
        {
            if (Accepted(id) && id != tracked && !Done(id))
            {
                result.push_back(id);
            }
        }
        return result;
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
        Layout l(width, height);
        if (x < l.right || x > l.x + l.w - 24 || y < l.listY || y > l.y + l.h - 38)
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
        Layout l(width, height);
        const Color background{0.19f, 0.22f, 0.34f}, border{0.59f, 0.63f, 0.79f};
        r.Rect(0, 0, float(width), float(height), {0.01f, 0.02f, 0.015f, 0.8f});
        r.Rect(l.x - 2, l.y - 2, l.w + 4, l.h + 4, border);
        r.Rect(l.x, l.y, l.w, l.h, background);
        r.Text(l.x + 24, l.y + 22, L"진행 중인 퀘스트", {0.97f, 0.84f, 0.55f}, 0.9f);
        r.Text(l.right, l.y + 22, L"수락한 퀘스트", {0.97f, 0.84f, 0.55f}, 0.9f);
        float leftWidth = l.w * 0.48f - 32;
        r.Rect(l.x + 20, l.listY, leftWidth, l.h - 112, {0.085f, 0.10f, 0.17f});
        auto paragraph = [&](float x, float y, float w, const std::wstring& text, float size)
        {
            auto rows = r.WrapText(text, w, size);
            for (size_t i = 0; i < rows.size(); ++i)
            {
                r.Text(x, y + i * 25, rows[i], Color(), size);
            }
        };
        if (Accepted(tracked))
        {
            paragraph(l.x + 36, l.listY + 24, leftWidth - 32, Title(tracked), 1);
            paragraph(l.x + 36, l.listY + 95, leftWidth - 32, Description(tracked), 0.8f);
            paragraph(l.x + 36, l.listY + l.h - 260, leftWidth - 32, Condition(tracked), 0.75f);
        }
        else
        {
            paragraph(l.x + 36, l.listY + 24, leftWidth - 32, L"수락한 퀘스트가 없습니다.", 0.8f);
        }
        auto list = Others();
        for (int row = 0; row < 3 && row + scroll < int(list.size()); ++row)
        {
            int id = list[row + scroll];
            float top = l.listY + row * l.card;
            r.Rect(l.right, top, l.x + l.w - 24 - l.right, l.card - 12, {0.085f, 0.10f, 0.17f});
            paragraph(l.right + 14, top + 16, l.x + l.w - 132 - l.right, Title(id), 0.75f);
            paragraph(l.right + 14, top + 65, l.x + l.w - 48 - l.right, Condition(id), 0.65f);
            r.Rect(l.x + l.w - 112, top + 20, 74, 35, {0.38f, 0.43f, 0.29f});
            r.Text(l.x + l.w - 75, top + 37.5f, L"추적", Color(), 0.8f, true, true);
        }
        r.Text(l.x + 24, l.y + l.h - 28, L"Q 닫기", Color(), 0.7f);
        r.Text(l.right, l.y + l.h - 28, L"목록 위에서 마우스 휠로 이동", Color(), 0.65f);
    }
};
