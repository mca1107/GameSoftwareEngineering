#include "../FoxAndRose/QuestJournal.h"
#include <cassert>

int main()
{
    StaminaState stamina;
    assert(stamina.CanSprint());
    for (int i = 0; i < 120; ++i)
    {
        stamina.Update(0.05f, true);
    }
    assert(stamina.value == 0 && !stamina.CanSprint());
    stamina.Update(1, false);
    assert(!stamina.CanSprint());
    stamina.Update(2, false);
    assert(stamina.CanSprint());
    stamina.Update(100, false);
    assert(stamina.value == 100);
    auto& map = SharedWorldMap();
    map.Generate(15);
    QuestJournal journal;
    assert(journal.Others().empty());
    map.trailQuest = true;
    assert(journal.Accepted(0));
    assert(std::wstring(journal.Title(0)) == L"지도의 길을 따라가기");
    map.bridgeQuest = true;
    assert(std::wstring(journal.Title(0)) == L"다리 수리하기");
    assert(journal.Others().empty());
    assert(journal.Accepted(0) && !journal.Accepted(1));
    map.CollectBridgeMaterial(0);
    map.CollectBridgeMaterial(1);
    assert(journal.Condition(0) == L"통나무 1/3 · 로프 1/2");
    for (int source : {2, 3, 4})
    {
        map.CollectBridgeMaterial(source);
    }
    assert(journal.Condition(0) == L"다리 앞의 거대 크리처 처치하기");
    map.bridgeBossDefeated = true;
    assert(journal.Condition(0) == L"다리로 이동해 수리하기");
    assert(map.RepairBridge());
    assert(std::wstring(journal.Title(0)) == L"지도의 길을 따라가기");
    assert(!journal.Done(0));
    assert(journal.Condition(0) == L"수리한 다리를 건너기");
    map.trailFinished = true;
    assert(journal.Done(0));
    assert(journal.Condition(0) == L"완료");
    for (const auto& object : map.objects)
    {
        for (int y = int(object.p.y); y < int(std::ceil(object.p.y + object.d)); ++y)
        {
            for (int x = int(object.p.x); x < int(std::ceil(object.p.x + object.w)); ++x)
            {
                assert(map.At(x, y) != WorldTerrain::River);
                assert(map.At(x, y) != WorldTerrain::Bridge);
            }
        }
    }
}
