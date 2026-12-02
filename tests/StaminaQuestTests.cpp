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
    map.bridgeQuest = true;
    assert(journal.Others().size() == 4);
    QuestJournal::Layout layout(1280, 800);
    journal.Mouse(1280, 800, int(layout.x + layout.w - 75), int(layout.listY + 35), 0);
    assert(journal.tracked == 1);
    auto others = journal.Others();
    assert(others.front() == 0);
    map.CollectBridgeMaterial(0);
    journal.Refresh();
    assert(journal.tracked == 0);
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
