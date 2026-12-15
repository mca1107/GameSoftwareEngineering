#pragma once
#include "WorldMap.h"
#include "MonitoringState.h"
#include "QuestJournal.h"
#include "FieldCombat.h"
#include "InventoryPanel.h"
#ifdef FAR_ACTOR_SCENE
#include "SceneGraph.h"
#endif

class Wilderness
{
public:
    QuestJournal journal;
    StaminaState stamina;
    Vec2 position;
    int region = 0;
    float time = 0;
    int facing = 0;
    bool moving = false;

    Wilderness() : position(SharedWorldMap().Chapter1Spawn())
    {
        // Chapter 1 returns onto the clear center of the exit road.
#ifdef FAR_ACTOR_SCENE
        m_Scene.Root()
            .CreateChild<Actor>("FieldTerrain")
            .SetDraw(ActorLayer::Ground,
                     [this](const Actor&, Renderer& r)
                     {
                         DrawTerrain(r);
                     });
        const auto& map = SharedWorldMap();
        for (const auto& object : map.objects)
        {
            auto& actor = m_Scene.Root().CreateChild<SceneryActor>(object);
            actor.SetDraw(
                (object.shape == FieldShape::Floor || object.shape == FieldShape::Chapter1ExitFloor)
                    ? ActorLayer::Ground
                    : ActorLayer::World,
                [this](const Actor& a, Renderer& r)
                {
                    DrawObject(r, static_cast<const SceneryActor&>(a).object);
                });
            m_Scenery.push_back(&actor);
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
        for (int id = 2; id < 5; ++id)
        {
            auto& actor =
                m_Scene.Root().CreateChild<Actor>("BridgeMaterial", QuestTargetPosition(id));
            actor.SetDraw(ActorLayer::World,
                          [this, id](const Actor&, Renderer& r)
                          {
                              DrawQuestObject(r, id);
                          });
        }
        m_Fox = &m_Scene.Root().CreateChild<Actor>("FieldFox", position);
        m_Fox->SetDraw(ActorLayer::World,
                       [this](const Actor&, Renderer& r)
                       {
                           DrawFox(r);
                       });
        m_Combat.Initialize(m_Scene,
                            [this](const FieldCombat::Unit& u, Renderer& r)
                            {
                                m_Combat.DrawUnit(
                                    r, u, Project(u.LocalPosition()), m_Scale / 28, position);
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
        for (int i = 0; i < 2; ++i)
        {
            auto& npc = m_RegionScene.Root().CreateChild<Actor>("TestNpc");
            npc.SetDraw(ActorLayer::World,
                        [this, i](const Actor&, Renderer& r)
                        {
                            DrawTestNpc(r, i);
                        });
            m_TestNpcActors[i] = &npc;
        }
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
#else
        m_Combat.Initialize();
#endif
        Reveal();
    }

    // First river column at the broken bridge in WorldMap.
    static constexpr float WestBankEnd = 165.0f;

    MonitoringStage MonitoringField() const
    {
        MonitoringStage stage;
        stage.id = 0;
        stage.name = "야생 지대 · 서쪽";
        stage.loaded = true;
        for (const auto* unit : m_Combat.units)
        {
            if (unit->LocalPosition().x >= WestBankEnd)
                continue;
            if (unit->kind == FieldCombat::Kind::Merchant && unit->active && unit->village < 0)
            {
                stage.npcs.push_back({"merchant-" + std::to_string(stage.npcs.size() + 1),
                                      "떠돌이 상인 " + std::to_string(stage.npcs.size() + 1),
                                      unit == m_TalkingMerchant ? "대화 중"
                                      : region == 0             ? "교환 대기"
                                                                : "교환 대기 (지역 비활성)"});
            }
            if (unit->kind == FieldCombat::Kind::Enemy && unit->active && unit->hp > 0 &&
                SharedWorldMap().VillageAt(unit->LocalPosition()) < 0)
            {
                ++stage.monsters;
            }
        }
        return stage;
    }

    int CurrentVillage() const
    {
        return region == 0 ? SharedWorldMap().VillageAt(position) : -1;
    }

    std::vector<MonitoringStage> MonitoringVillages() const
    {
        std::vector<MonitoringStage> stages;
        const auto& map = SharedWorldMap();
        for (int i = 0; i < int(map.villages.size()); ++i)
        {
            if (map.villages[i].center.x >= WestBankEnd)
                continue;
            MonitoringStage stage;
            stage.id = 9 + i;
            stage.name = map.villages[i].name;
            stage.atmosphere = map.villages[i].atmosphere;
            stage.buildings = map.villages[i].buildings;
            stage.loaded = true;
            stage.status = CurrentVillage() == i ? "방문 중"
                           : m_VillageVisited[i] ? "방문 완료"
                                                 : "미방문";
            for (const auto* unit : m_Combat.units)
            {
                if (!unit->active || unit->LocalPosition().x >= WestBankEnd)
                {
                    continue;
                }
                if (unit->village == i)
                {
                    bool merchant = unit->kind == FieldCombat::Kind::Merchant;
                    stage.npcs.push_back(
                        {"village-" + std::to_string(i) + "-npc-" +
                             std::to_string(stage.npcs.size()),
                         merchant ? "마을 상인" : "주민 " + std::to_string(stage.npcs.size() + 1),
                         merchant ? (unit == m_TalkingMerchant ? "대화 중" : "교환 대기")
                         : region == 0 && WorldMap::Distance(position, unit->home) < 45 ? "산책 중"
                                                                                        : "대기"});
                }
                if (unit->kind == FieldCombat::Kind::Enemy && unit->hp > 0 &&
                    map.VillageAt(unit->LocalPosition()) == i)
                {
                    ++stage.monsters;
                }
            }
            stages.push_back(stage);
        }
        return stages;
    }

    InventoryStatus Status() const
    {
        return m_Combat.Status();
    }

    bool StoryStopped() const
    {
        return !region && m_Combat.stats.hp <= 0;
    }

    void SkipMaterials()
    {
        auto& map = SharedWorldMap();
        if (region || map.bridgeRepaired)
            return;
        map.trailQuest = map.bridgeQuest = true;
        map.timber = 3;
        map.rope = 2;
        // Leave both NPCs available for their own quests.
        map.rewards[2] = map.rewards[3] = map.rewards[4] = true;
        journal.tracked = 0;
        journal.Refresh();
    }

    bool DialogueActive() const
    {
        return !region && (m_MerchantDialogue != MerchantDialogue::None ||
                           (m_IntroPage >= 0 && m_IntroPage < 3) || m_Lesson != 0 ||
                           !m_QuestLine.empty() || !m_VillageLines.empty());
    }

    void AdvanceDialogue()
    {
        if (!m_VillageLines.empty())
        {
            if (++m_VillagePage < m_VillageLines.size())
                return;
            auto& map = SharedWorldMap();
            if (m_VillageFinish == 1)
            {
                map.forestQuest = 1;
                journal.tracked = 1;
                m_Combat.EnsureForestTargets(
                    [this](Vec2 p)
                    {
                        Vec2 q = Project(p);
                        return q.x >= -80 && q.x <= m_Width + 80 && q.y >= -20 &&
                               q.y <= m_Height + 120;
                    });
            }
            if (m_VillageFinish == 2)
            {
                map.rescueQuest = 1;
                journal.tracked = 2;
            }
            if (m_VillageFinish == 3)
                map.rescueQuest = 2;
            if (m_VillageFinish == 4 && map.forestQuest == 1)
            {
                map.forestQuest = 2;
                map.CollectBridgeMaterial(0);
                m_Combat.medicine += 2;
            }
            if (m_VillageFinish == 5 && map.rescueQuest == 2)
            {
                map.rescueQuest = 3;
                map.CollectBridgeMaterial(1);
                m_Combat.medicine += 2;
                if (auto* leo = Leo())
                    leo->home = leo->LocalPosition();
            }
            m_VillageLines.clear();
            m_VillagePage = 0;
            m_VillageFinish = 0;
            return;
        }
        if (!m_QuestLine.empty())
        {
            m_QuestLine.clear();
            return;
        }
        if (m_MerchantDialogue == MerchantDialogue::Reply)
        {
            m_MerchantDialogue = MerchantDialogue::None;
            m_TalkingMerchant = nullptr;
        }
        else if (m_MerchantDialogue == MerchantDialogue::None && m_Lesson != 0)
        {
            if (++m_LessonPage >= (m_Lesson == 4 ? 3 : 2))
            {
                if (m_Lesson == 1)
                {
                    Journey().dashUnlocked = true;
                }
                else if (m_Lesson == 2)
                {
                    Journey().attackUnlocked = true;
                }
                m_Lesson = 0;
            }
        }
        else if (m_MerchantDialogue == MerchantDialogue::None && DialogueActive())
        {
            ++m_IntroPage;
        }
    }

    void Click(bool ranged, int x, int y)
    {
        if (region || m_Arrived)
            return;
        if (StoryStopped())
        {
            if (!ranged && x >= m_Width / 2 - 140 && x <= m_Width / 2 + 140 &&
                y >= m_Height / 2 + 15 && y <= m_Height / 2 + 65)
                m_Combat.ContinueStory();
            return;
        }
        if (DialogueActive())
        {
            if (m_MerchantDialogue == MerchantDialogue::Offer)
            {
                if (!ranged && x >= m_Width - 212 && x <= m_Width - 48)
                {
                    float top = MerchantChoicesTop();
                    if (y >= top + 16 && y <= top + 54)
                    {
                        ChooseMerchant(true);
                    }
                    else if (y >= top + 64 && y <= top + 102)
                    {
                        ChooseMerchant(false);
                    }
                }
                return;
            }
            if (!ranged)
                AdvanceDialogue();
            return;
        }
        float sx = (x - m_Width * 0.5f) / m_Scale, sy = (y - m_Height * 0.53f) / m_Scale;
        Vec2 target{position.x + sy + sx * 0.5f, position.y + sy - sx * 0.5f};
        for (const auto* u : m_Combat.units)
        {
            if (!u->active || u->kind != FieldCombat::Kind::Enemy)
                continue;
            Vec2 s = Project(u->LocalPosition());
            float modelScale = FieldCombat::CreatureScale(*u) * m_Scale / 28;
            if (std::abs(x - s.x) < 35 * modelScale && y > s.y - 75 * modelScale &&
                y < s.y + 5 * modelScale)
            {
                target = u->LocalPosition();
                break;
            }
        }
        const float diagonal = 0.70710678f;
        const Vec2 forward = facing == 1   ? Vec2{-diagonal, diagonal}
                             : facing == 2 ? Vec2{diagonal, -diagonal}
                             : facing == 3 ? Vec2{-diagonal, -diagonal}
                                           : Vec2{diagonal, diagonal};
        if (m_Combat.knockbackTime <= 0 && m_Combat.Attack(position, target, ranged, forward))
        {
            if (ranged)
            {
                m_RangedUsed = true;
            }
            else
            {
                m_MeleeUsed = true;
            }
        }
    }

    bool Interact()
    {
        if (region || !CanAct())
        {
            return false;
        }
        auto& map = SharedWorldMap();
        if (m_Combat.CollectFang(position))
            return true;
        int target = NearbyQuestTarget();
        if (target == 6)
        {
            VillageDialogue(3);
            return true;
        }
        if (target == 0 || target == 1)
        {
            if (target == 0)
                VillageDialogue(map.forestQuest == 0 ? 1 : map.forestKills >= 10 ? 4 : 6);
            else
                VillageDialogue(map.rescueQuest == 0 ? 2 : map.rescueQuest == 2 ? 5 : 7);
            return true;
        }
        if (target >= 0)
        {
            if (target == 5)
            {
                if (!map.bridgeQuest)
                {
                    map.bridgeQuest = true;
                    m_QuestLine = L"'다리가 끊어져서 건너갈 수 없네. 재료를 구해서 다리를 고쳐야 "
                                  L"할 것 같아.'";
                }
                else if (map.timber >= 3 && map.rope >= 2 && !map.bridgeBossDefeated)
                {
                    m_QuestLine = L"'다리를 고치려면 먼저 저 크리처를 쓰러뜨려야 해.'";
                }
                else if (map.RepairBridge())
                {
                    journal.tracked = 0;
                    journal.Refresh();
                    m_QuestLine = L"'다 고쳤어. 이제 강을 건널 수 있겠네.'";
                }
                else
                {
                    m_QuestLine = L"'통나무 3개와 로프 2개가 필요해. 주변을 더 찾아보자.'";
                }
            }
            else
            {
                map.CollectBridgeMaterial(target);
                if (target == 0 || target == 3 || target == 4)
                {
                    m_QuestLine = L"'통나무를 하나 얻었어.'";
                }
                else
                {
                    m_QuestLine = L"'로프를 하나 얻었어.'";
                }
            }
            moving = m_Running = false;
            return true;
        }
        m_TalkingMerchant = m_Combat.NearbyMerchant(position);
        if (m_TalkingMerchant)
        {
            moving = m_Running = false;
            m_MerchantDialogue = MerchantDialogue::Offer;
            return true;
        }
        return m_Combat.Interact(position);
    }

    void Heal()
    {
        if (!region && CanAct())
        {
            const int before = m_Combat.medicine;
            m_Combat.Heal(m_HealingLesson && !m_HealingDone);
            if (m_HealingLesson && m_Combat.medicine < before)
                m_HealingDone = true;
        }
    }

    bool CanAct() const
    {
        return !m_Arrived && !DialogueActive() && (region || m_Combat.stats.hp > 0);
    }

    void Update(float dt, const bool* keys)
    {
#ifdef FAR_ACTOR_SCENE
        ProfileScope profile(ProfileMetric::Chapter2Update);
#endif
        if (Journey().ending != JourneyEnding::None || !CanAct())
            return;
        dt = (std::max)(0.0f, (std::min)(dt, 0.05f));
        time += dt;
        if (region == 2 && m_TestNpcsCreated)
        {
            m_TestNpcTime += dt;
            for (int index = 0; index < 2; ++index)
            {
                if (WorldMap::Distance(m_RegionPosition, TestNpcPosition(index)) < 0.65f)
                {
                    m_TestNpcTime -= dt;
                    break;
                }
            }
        }
        float x = (keys['d'] ? 1.0f : 0) - (keys['a'] ? 1.0f : 0);
        float y = (keys['s'] ? 1.0f : 0) - (keys['w'] ? 1.0f : 0);
        moving = (x != 0 || y != 0) && m_Combat.knockbackTime <= 0;
        m_Running = moving && keys[16] && Journey().dashUnlocked && stamina.CanSprint();
        if (moving)
        {
            facing = x < 0 ? 1 : x > 0 ? 2 : y < 0 ? 3 : 0;
            Vec2 delta{x + 2 * y, 2 * y - x};
            float length = WorldMap::Distance({}, delta);
            delta.x *= (2.5f * 30 / 28) * (m_Running ? 1.5f : 1.0f) * dt / length;
            delta.y *= (2.5f * 30 / 28) * (m_Running ? 1.5f : 1.0f) * dt / length;
            if (region)
            {
                Vec2 previous = m_RegionPosition;
                m_RegionPosition.x =
                    (std::max)(1.0f, (std::min)(15.0f, m_RegionPosition.x + delta.x));
                m_RegionPosition.y =
                    (std::max)(1.0f, (std::min)(15.0f, m_RegionPosition.y + delta.y));
                if (region == 2 && m_TestNpcsCreated)
                {
                    for (int index = 0; index < 2; ++index)
                    {
                        if (WorldMap::Distance(m_RegionPosition, TestNpcPosition(index)) < 0.65f &&
                            WorldMap::Distance(m_RegionPosition, TestNpcPosition(index)) <
                                WorldMap::Distance(previous, TestNpcPosition(index)))
                        {
                            m_RegionPosition = previous;
                            break;
                        }
                    }
                }
            }
            else
            {
                Vec2 before = position;
                m_Combat.MoveCharacter(position, delta);
                float travelled = WorldMap::Distance(before, position);
                moving = travelled > 0.0001f;
                m_Running = m_Running && moving;
                if (Journey().Completed(1))
                {
                    if (m_HealingDone)
                    {
                        m_AfterCombatDistance += travelled;
                    }
                    if (m_Running)
                    {
                        m_DashDistance += travelled;
                    }
                }
                Reveal();
            }
        }
        if (!region && SharedWorldMap().rescueQuest == 1 && !SharedWorldMap().leoSeen && Leo())
        {
            Vec2 p = Project(Leo()->LocalPosition());
            if (p.x > 0 && p.x < m_Width && p.y > 60 && p.y < m_Height &&
                SharedWorldMap().ClearLine(position, Leo()->LocalPosition()))
            {
                SharedWorldMap().leoSeen = true;
                m_QuestLine = L"'어디선가 어린아이의 울음소리가 들린다.'";
                moving = m_Running = false;
            }
        }
        stamina.Update(dt, m_Running);
        // Do not start a second dialogue on the frame Leo is discovered.
        if (DialogueActive())
            return;
        journal.Refresh();
        if (!region)
        {
            int village = CurrentVillage();
            if (village >= 0)
            {
                m_VillageVisited[village] = true;
            }
            if (Journey().Completed(1) && Journey().attackUnlocked && !Journey().dashUnlocked &&
                m_HealingDone && m_AfterCombatDistance >= 18.0f)
            {
                StartLesson(1);
                return;
            }
            if (Journey().Completed(1) && !Journey().attackUnlocked &&
                m_Combat.BeginCombatLesson(position))
            {
                StartLesson(2);
                return;
            }
            if (Journey().attackUnlocked && m_MeleeUsed && m_RangedUsed && !m_HealingLesson &&
                m_Combat.tutorialEnemy && m_Combat.tutorialEnemy->hp <= 0)
            {
                m_HealingLesson = true;
                auto& stats = m_Combat.stats;
                if (!m_Combat.damageTaken)
                    stats.hp = (std::max)(1, stats.hp - 10);
                m_Combat.medicine = (std::max)(1, m_Combat.medicine);
                StartLesson(3);
                return;
            }
            const auto& questMap = SharedWorldMap();
            if (questMap.bridgeQuest && questMap.timber >= 3 && questMap.rope >= 2 &&
                !m_MaterialsAnnounced)
            {
                m_MaterialsAnnounced = true;
                journal.tracked = 0;
                if (WorldMap::Distance(position, {163, 120}) > 2.5f)
                {
                    moving = m_Running = false;
                    m_QuestLine = L"'드디어 다리를 수리할 재료를 다 모았어. 이제 다리로 돌아가자.'";
                    return;
                }
            }
            const Vec2 guardian = Project(m_Combat.arenaCenter);
            const bool inView =
                guardian.x >= 0 && guardian.x < m_Width && guardian.y >= 0 && guardian.y < m_Height;
            // Invert the isometric projection at the farthest viewport corner, plus mesh padding.
            const float spawnDistance = std::hypot(m_Width * 0.5f, m_Height * 1.06f) *
                                            0.707107f / m_Scale + 10.0f;
            if (m_Combat.ObserveBridgeBoss(position, inView, spawnDistance))
            {
                StartLesson(4);
                return;
            }
            m_Combat.Update(dt, position, time);
            if (StoryStopped())
                return;
            if (SharedWorldMap().bridgeRepaired && position.x >= 175 && position.y >= 117 &&
                position.y <= 124)
            {
                m_Arrived = true;
                SharedWorldMap().trailFinished = true;
                moving = m_Running = false;
            }
        }
    }

    int NearbyRegion() const
    {
        // The Chapter 1 exit is scenery only. Chapter 2 arrival has its own ending trigger.
        return -1;
    }

    void EnterRegion(int chapter)
    {
        region = chapter;
        if (chapter == 2)
        {
            m_TestNpcsCreated = true;
        }
        m_RegionPosition = {8, 12};
    }

    void ReturnToField(int chapter)
    {
        region = 0;
        SharedWorldMap().trailQuest = true;
        position =
            chapter == 1 ? SharedWorldMap().Chapter1Spawn() : SharedWorldMap().regions[chapter - 1];
        // Chapter 1 returns onto the clear center of the exit road.
        if (chapter == 1 && !m_IntroShown)
        {
            m_IntroShown = true;
            m_IntroPage = 0;
            moving = false;
        }
        Reveal();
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
            for (int i = 0; i < 2; ++i)
            {
                m_TestNpcActors[i]->SetWorldPosition(TestNpcPosition(i));
                m_TestNpcActors[i]->SetVisible(region == 2 && m_TestNpcsCreated);
            }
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
        for (auto* a : m_Scenery)
            a->SetVisible(ObjectVisible(a->object));
        for (auto* u : m_Combat.units)
            u->SetVisible(u->active && Visible(u->LocalPosition()));
        r.DrawScene(m_Scene, {position, width, height, m_Scale}, time, SceneOrdering::Footprint);
#else
        r.Begin(time);
        DrawTerrain(r);
#ifndef FAR_ACTOR_SCENE
        for (int id = 2; id < 5; ++id)
        {
            DrawQuestObject(r, id);
        }
#endif

        struct Item
        {
            Vec2 p;
            int kind, index;
            float depth;
        };

        std::vector<Item> items;
        const auto& map = SharedWorldMap();
        ForNearbyObjects(
            [&](int id)
            {
                const auto& o = map.objects[id];
                if (!ObjectVisible(o))
                    return;
                if (o.shape == FieldShape::Floor || o.shape == FieldShape::Chapter1ExitFloor)
                {
                    DrawObject(r, o);
                    return;
                }
                items.push_back({o.p, 0, id, o.p.x + o.p.y + (o.solid ? (o.w + o.d) * 0.5f : 0)});
            });
        for (int i = 0; i < 8; ++i)
            if (Visible(map.regions[i]))
                items.push_back({map.regions[i], 1, i, map.regions[i].x + map.regions[i].y});
        for (int i = 0; i < int(m_Combat.units.size()); ++i)
        {
            const auto& u = *m_Combat.units[i];
            if (u.active && Visible(u.LocalPosition()))
                items.push_back(
                    {u.LocalPosition(), 2, i, u.LocalPosition().x + u.LocalPosition().y});
        }
        items.push_back({position, 3, 0, position.x + position.y});
        std::stable_sort(items.begin(),
                         items.end(),
                         [](const Item& a, const Item& b)
                         {
                             return a.depth < b.depth;
                         });

        struct Bounds
        {
            float left, top, right, bottom;
            float screenLeft, screenTop, screenRight, screenBottom;
            bool solid;
        };

        std::vector<Bounds> bounds;
        for (const auto& item : items)
        {
            if (item.kind == 0 && map.objects[item.index].solid)
            {
                const auto& o = map.objects[item.index];
                bounds.push_back({o.p.x,
                                  o.p.y,
                                  o.p.x + o.w,
                                  o.p.y + o.d,
                                  Project({o.p.x, o.p.y + o.d}).x - 6,
                                  Project(o.p, o.h).y - 16,
                                  Project({o.p.x + o.w, o.p.y}).x + 6,
                                  Project({o.p.x + o.w, o.p.y + o.d}).y + 6,
                                  true});
            }
            else
            {
                Vec2 p = Project(item.p);
                bounds.push_back({item.p.x,
                                  item.p.y,
                                  item.p.x,
                                  item.p.y,
                                  p.x - 40 * m_Scale / 30,
                                  p.y - 100 * m_Scale / 30,
                                  p.x + 40 * m_Scale / 30,
                                  p.y + 12,
                                  false});
            }
        }
        std::vector<std::vector<size_t>> after(items.size());
        std::vector<int> incoming(items.size(), 0);
        for (size_t i = 0; i < items.size(); ++i)
            for (size_t j = i + 1; j < items.size(); ++j)
            {
                const auto& a = bounds[i];
                const auto& b = bounds[j];
                if ((!a.solid && !b.solid) || a.screenRight < b.screenLeft ||
                    b.screenRight < a.screenLeft || a.screenBottom < b.screenTop ||
                    b.screenBottom < a.screenTop)
                    continue;
                bool aBehind = a.right <= b.left || a.bottom <= b.top;
                bool bBehind = b.right <= a.left || b.bottom <= a.top;
                if (aBehind == bBehind)
                    continue;
                size_t first = aBehind ? i : j, second = aBehind ? j : i;
                after[first].push_back(second);
                ++incoming[second];
            }
        std::priority_queue<size_t, std::vector<size_t>, std::greater<size_t>> ready;
        std::vector<bool> drawn(items.size(), false);
        for (size_t i = 0; i < items.size(); ++i)
            if (!incoming[i])
                ready.push(i);
        size_t fallback = 0;
        for (size_t count = 0; count < items.size();)
        {
            if (ready.empty())
            {
                while (fallback < items.size() && drawn[fallback])
                    ++fallback;
                ready.push(fallback);
            }
            size_t index = ready.top();
            ready.pop();
            if (drawn[index])
                continue;
            drawn[index] = true;
            ++count;
            for (size_t next : after[index])
                if (--incoming[next] == 0 && !drawn[next])
                    ready.push(next);
            const auto& item = items[index];
            if (item.kind == 0)
                DrawObject(r, map.objects[item.index]);
            else if (item.kind == 1)
                DrawEntrance(r, item.index);
            else if (item.kind == 2)
                m_Combat.DrawUnit(
                    r, *m_Combat.units[item.index], Project(item.p), m_Scale / 28, position);
            else
                DrawFox(r);
        }
        r.FinishWorld(time);
        DrawHud(r);
        r.Flush();
#endif
    }

private:
    struct VillageLine
    {
        const wchar_t* name;
        const wchar_t* text;
    };

    std::vector<VillageLine> m_VillageLines;
    size_t m_VillagePage = 0;
    int m_VillageFinish = 0;

    FieldCombat::Unit* Leo() const
    {
        for (auto* u : m_Combat.units)
            if (u->leo)
                return u;
        return nullptr;
    }

    void VillageDialogue(int kind);
    std::wstring m_QuestLine;
    bool m_Arrived = false;

    Vec2 QuestTargetPosition(int id) const
    {
        const auto& map = SharedWorldMap();
        if (id == 6 && Leo())
            return Leo()->LocalPosition();
        if (id < 2)
        {
            for (const auto* unit : m_Combat.units)
            {
                if (unit->kind == FieldCombat::Kind::Resident && unit->questGiver &&
                    unit->village == id)
                {
                    return unit->LocalPosition();
                }
            }
            return map.villages[id].center;
        }
        return id == 2 ? map.ruinReward : id < 5 ? map.logs[id - 3] : Vec2{163, 120};
    }

    int NearbyQuestTarget() const
    {
        const auto& map = SharedWorldMap();
        int nearest = -1;
        float distance = 2.5f;
        for (int id = 0; id < 7; ++id)
        {
            if (id == 6 ? map.rescueQuest != 1 : id < 5 ? map.rewards[id] : map.bridgeRepaired)
            {
                continue;
            }
            Vec2 target = QuestTargetPosition(id);
            float current = WorldMap::Distance(position, target);
            // The prompt and F interaction must agree on whether Leo has reached his grandfather.
            if (id == 1 && map.rescueQuest == 2 && current < distance)
            {
                const auto* leo = Leo();
                if (!leo || WorldMap::Distance(leo->LocalPosition(), target) >= 4)
                    continue;
            }
            if (current < distance && map.ClearLine(position, target))
            {
                distance = current;
                nearest = id;
            }
        }
        return nearest;
    }

    void DrawQuestGuidance(Renderer& r)
    {
        const auto& map = SharedWorldMap();
        std::vector<std::pair<Vec2, GoalIcon>> targets;
        if (journal.tracked == 1)
        {
            if (map.forestKills >= 10)
                targets.push_back({QuestTargetPosition(0), GoalIcon::Talk});
            else
                for (auto* u : m_Combat.units)
                    if (u->active && u->kind == FieldCombat::Kind::Enemy &&
                        WorldMap::Distance(u->LocalPosition(), map.villages[0].center) <= 45)
                        targets.push_back({u->LocalPosition(), GoalIcon::Hunt});
            std::sort(targets.begin(),
                      targets.end(),
                      [this](const auto& a, const auto& b)
                      {
                          return WorldMap::Distance(position, a.first) <
                                 WorldMap::Distance(position, b.first);
                      });
            if (targets.size() > 10)
                targets.resize(10);
        }
        else if (journal.tracked == 2)
            targets.push_back(
                {map.rescueQuest == 1 ? QuestTargetPosition(6) : QuestTargetPosition(1),
                 GoalIcon::Talk});
        else if (!map.bridgeQuest)
        {
            targets.push_back({{163, 120}, GoalIcon::Depart});
        }
        else if (map.bridgeRepaired)
        {
            targets.push_back({{175.5f, 120}, GoalIcon::Depart});
        }
        else if (journal.tracked == 0 && map.bridgeQuest && !map.bridgeBossDefeated &&
                 map.timber >= 3 && map.rope >= 2)
        {
            for (const auto* u : m_Combat.units)
                if (u->bridgeBoss && u->active && u->kind == FieldCombat::Kind::Enemy)
                    targets.push_back({u->LocalPosition(), GoalIcon::Hunt});
            if (targets.empty())
                targets.push_back({{163, 120}, GoalIcon::Depart});
        }
        else if (journal.tracked == 0 && map.timber >= 3 && map.rope >= 2)
        {
            targets.push_back({{163, 120}, GoalIcon::Depart});
        }
        else
        {
            for (int id = 0; id < 5; ++id)
            {
                bool selected = journal.tracked == 0 ||
                                (journal.tracked < 4 ? id == journal.tracked - 1 : id >= 3);
                if (selected && !map.rewards[id])
                {
                    targets.push_back(
                        {QuestTargetPosition(id), id < 2 ? GoalIcon::Talk : GoalIcon::Supplies});
                }
            }
        }
        std::vector<Vec2> occupied;
        for (const auto& target : targets)
        {
            Vec2 p = Project(target.first);
            if (p.x >= 0 && p.x < m_Width && p.y >= 0 && p.y < m_Height)
            {
                float phase = std::fmod(time, 1.6f) / 1.6f;
                r.Ellipse(
                    p, 25 + phase * 16, 12 + phase * 8, {1, 0.82f, 0.25f, (1 - phase) * 0.4f});
            }
            else
            {
                Vec2 guide = PlaceGuideIcon(
                    float(m_Width), float(m_Height), p, Journey().attackUnlocked, occupied, 350);
                DrawGoalIcon(r, guide, target.second);
                occupied.push_back(guide);
            }
        }
    }

    void DrawQuestObject(Renderer& r, int id)
    {
        const auto& map = SharedWorldMap();
        if (map.rewards[id])
        {
            return;
        }
        Vec2 p = QuestTargetPosition(id);
        if (!Visible(p, 80))
        {
            return;
        }
        Vec2 a = Project(p, 0.3f);
        if (id >= 3)
        {
            Vec2 b = Project({p.x + 1.0f, p.y}, 0.3f);
            r.Line(a, b, 12 * m_Scale / 28, {0.43f, 0.27f, 0.12f});
            r.Ellipse(b, 5 * m_Scale / 28, 7 * m_Scale / 28, {0.74f, 0.56f, 0.32f});
        }
        else
        {
            r.Ellipse(a, 13, 7, {0.77f, 0.65f, 0.40f});
            r.Ellipse(a, 8, 3, {0.30f, 0.28f, 0.19f});
        }
    }

    float MerchantChoicesTop() const
    {
        return m_Height - 230.0f - 116.0f;
    }

    enum class MerchantDialogue
    {
        None,
        Offer,
        Reply
    };
    MerchantDialogue m_MerchantDialogue = MerchantDialogue::None;
    FieldCombat::Unit* m_TalkingMerchant = nullptr;
    std::wstring m_MerchantReply;

    void ChooseMerchant(bool trade)
    {
        if (m_MerchantDialogue != MerchantDialogue::Offer)
        {
            return;
        }
        constexpr int scrapCost = 5, hideCost = 3;
        const bool hasItems = m_Combat.scrap >= scrapCost && m_Combat.creatureHide >= hideCost;
        if (trade && hasItems)
        {
            m_Combat.scrap -= scrapCost;
            m_Combat.creatureHide -= hideCost;
            ++m_Combat.medicine;
            m_MerchantReply = L"좋은 선택이야, 친구.";
        }
        else if (trade)
        {
            m_MerchantReply = L"장난해? 물건을 가져와야지.";
        }
        else
        {
            m_MerchantReply = hasItems ? L"아쉽네, 다음에 또 봐." : L"물건 구해오면 다시 와.";
        }
        m_MerchantDialogue = MerchantDialogue::Reply;
    }

    int m_Width = 1280, m_Height = 800;
    float m_Scale = 28;
    Vec2 m_RegionPosition{8, 12};
    bool m_TestNpcsCreated = false;
    std::array<bool, 5> m_VillageVisited{};
    float m_TestNpcTime = 0;
    FieldCombat m_Combat;
    std::array<bool, WorldMap::Width * WorldMap::Height> m_Explored{};
    bool m_Running = false;
    float m_DashDistance = 0, m_AfterCombatDistance = 0;
    bool m_HealingLesson = false, m_HealingDone = false, m_MaterialsAnnounced = false;
    bool m_MeleeUsed = false, m_RangedUsed = false;
    int m_Lesson = 0, m_LessonPage = 0;

    void StartLesson(int lesson)
    {
        m_Lesson = lesson;
        m_LessonPage = 0;
        moving = m_Running = false;
    }

    bool m_IntroShown = false;
    int m_IntroPage = -1;
#ifdef FAR_ACTOR_SCENE
    struct SceneryActor : Actor
    {
        const FieldObject& object;

        explicit SceneryActor(const FieldObject& o) : Actor("FieldScenery", o.p), object(o)
        {
        }

        RenderFootprint Footprint() const override
        {
            return {object.w, object.d, object.h, object.solid};
        }
    };

    SceneGraph m_Scene, m_RegionScene;
    std::vector<SceneryActor*> m_Scenery;
    Actor* m_Fox = nullptr;
    Actor* m_RegionFox = nullptr;
    Actor* m_TestNpcActors[2] = {};
#endif

    void Reveal()
    {
        for (int y = (std::max)(0, int(position.y) - 12);
             y <= (std::min)(WorldMap::Height - 1, int(position.y) + 12);
             ++y)
            for (int x = (std::max)(0, int(position.x) - 12);
                 x <= (std::min)(WorldMap::Width - 1, int(position.x) + 12);
                 ++x)
                if (WorldMap::Distance(position, {x + 0.5f, y + 0.5f}) <= 12)
                    m_Explored[y * WorldMap::Width + x] = true;
    }

    template <class F> void ForNearbyObjects(F action) const
    {
        const auto& map = SharedWorldMap();
        int radius = int((m_Width * 0.5f + m_Height + 800) / m_Scale) + 2;
        int left = (std::max)(0, (int(position.x) - radius) / WorldMap::BucketSize);
        int right =
            (std::min)(WorldMap::Columns - 1, (int(position.x) + radius) / WorldMap::BucketSize);
        int top = (std::max)(0, (int(position.y) - radius) / WorldMap::BucketSize);
        int bottom =
            (std::min)(WorldMap::Rows - 1, (int(position.y) + radius) / WorldMap::BucketSize);
        for (int y = top; y <= bottom; ++y)
            for (int x = left; x <= right; ++x)
                for (int id : map.buckets[y * WorldMap::Columns + x])
                    action(id);
    }

    Vec2 Project(Vec2 p, float z = 0) const
    {
        Vec2 camera = region ? m_RegionPosition : position;
        float x = p.x - camera.x, y = p.y - camera.y;
        return {m_Width * 0.5f + (x - y) * m_Scale,
                m_Height * 0.53f + (x + y) * m_Scale * 0.5f - z * m_Scale};
    }

    bool Visible(Vec2 p, float margin = 120) const
    {
        Vec2 s = Project(p);
        return s.x > -margin && s.x < m_Width + margin && s.y > -margin && s.y < m_Height + margin;
    }

    bool ObjectVisible(const FieldObject& o) const
    {
        Vec2 left = Project({o.p.x, o.p.y + o.d});
        Vec2 right = Project({o.p.x + o.w, o.p.y});
        Vec2 top = Project(o.p, o.h);
        Vec2 bottom = Project({o.p.x + o.w, o.p.y + o.d});
        float margin = 48 * m_Scale / 28;
        return right.x + margin >= 0 && left.x - margin <= m_Width && bottom.y + margin >= 0 &&
               top.y - margin <= m_Height;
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
                  1,
                  material == 7 ? Vec2{float(x), float(y)} : Vec2{});
    }

    void DrawTerrain(Renderer& r)
    {
#ifdef FAR_ACTOR_SCENE
        ProfileScope profile(ProfileMetric::Chapter2Terrain);
#endif
        const auto& map = SharedWorldMap();
        int radius = int((m_Width * 0.5f + m_Height + 100) / m_Scale) + 2;
        for (int y = (std::max)(0, int(position.y) - radius);
             y < (std::min)(WorldMap::Height, int(position.y) + radius);
             ++y)
            for (int x = (std::max)(0, int(position.x) - radius);
                 x < (std::min)(WorldMap::Width, int(position.x) + radius);
                 ++x)
            {
                if (!Visible({float(x), float(y)}, 50))
                    continue;
                auto terrain = map.At(x, y);
                Color c =
                    WorldMap::Tint(terrain == WorldTerrain::Rock ? WorldTerrain::Meadow : terrain);
                float v = ((x * 17 + y * 31) % 7) * 0.005f;
                if (!map.InPlayableArea({x + 0.5f, y + 0.5f}))
                {
                    c = {0.055f, 0.075f, 0.065f};
                }
                c.r += v;
                c.g += v;
                Tile(r, x, y, c, map.At(x, y) == WorldTerrain::River ? 7 : 0);
                if (map.At(x, y) == WorldTerrain::Road && (x * 13 + y * 7) % 11 == 0)
                {
                    Vec2 p = Project({x + 0.5f, y + 0.5f});
                    r.Ellipse(p, 9, 3, {0.27f, 0.30f, 0.22f, 0.32f});
                }
            }
        for (int y = 210; y <= 222; ++y)
            if (Visible({44, float(y)}, 160))
                r.Line(Project({40, y + 0.5f}), Project({49, y + 0.5f}), 2, {0.29f, 0.19f, 0.10f});
        // Separate bank stubs leave a visible gap until the bridge has been repaired.
        for (int x = 165; x <= 174; ++x)
        {
            if (!map.bridgeRepaired && x != 165 && x != 174)
            {
                continue;
            }
            if (Visible({float(x), 120}, 80))
            {
                r.Line(
                    Project({x + 0.5f, 117}), Project({x + 0.5f, 124}), 2, {0.29f, 0.19f, 0.10f});
            }
        }
        if (m_Combat.bossState == FieldCombat::BossState::Fighting)
            DrawArena(r);
    }

    void DrawArena(Renderer& r) const
    {
        // An isometric ground circle projects to an ellipse with a 2:1 aspect ratio.
        const float sx = 1.41421356f * m_Scale;
        auto outline = [&](Vec2 center, float radius, Color color)
        {
            Vec2 last{center.x + radius, center.y};
            for (int i = 1; i <= 80; ++i)
            {
                float angle = i * 6.2831853f / 80;
                Vec2 next{center.x + radius * std::cos(angle),
                          center.y + radius * 0.5f * std::sin(angle)};
                r.Line(last, next, 2.5f, color);
                last = next;
            }
        };
        const auto& boss = *m_Combat.bridgeGuardian;
        if (boss.bossAttack != 0 || boss.windup <= 0)
            return;
        const Vec2 p = Project(boss.strikePoint);
        float radius = FieldCombat::SlamRadius * sx;
        float progress =
            (std::min)(1.0f,
                       (FieldCombat::SlamTime - boss.windup) / (FieldCombat::SlamTime - 0.05f));
        outline(p, radius, {1, 0.08f, 0.04f, 0.98f});
        r.Ellipse(p, radius, radius / 2, {0.9f, 0.02f, 0.01f, 0.12f + 0.81f * progress * progress});
        for (int layer = 1; layer <= 8; ++layer)
        {
            const float fill = radius * progress * (1 - (layer - 1) * 0.04f);
            r.Ellipse(p, fill, fill / 2, {1, 0.02f, 0.01f, 0.18f});
        }
    }

    void Block(Renderer& r,
               Vec2 p,
               float w,
               float d,
               float h,
               Color c,
               bool ruined = false,
               unsigned v = 0)
    {
        if (r.ResourceMesh("Wall", Project(p), w * m_Scale, d * m_Scale, h * m_Scale))
        {
            return;
        }
        Vec2 a = Project(p, h), b = Project({p.x + w, p.y}, h), e = Project({p.x + w, p.y + d}, h),
             f = Project({p.x, p.y + d}, h);
        Vec2 bg = Project({p.x + w, p.y}), eg = Project({p.x + w, p.y + d}),
             fg = Project({p.x, p.y + d});
        r.Surface(b, bg, eg, e, {c.r * 0.72f, c.g * 0.75f, c.b * 0.72f}, 2, d, h);
        r.Surface(f, e, eg, fg, c, 2, w, h);
        r.Surface(a, b, e, f, {c.r * 1.12f, c.g * 1.1f, c.b * 1.08f}, 2, w, d);
        if (!ruined)
            return;
        // Broken windows and ivy adhere to each wall's world coordinates.
        auto window = [&](Vec2 at, bool east, float length)
        {
            Vec2 end = east ? Vec2{at.x, at.y + length} : Vec2{at.x + length, at.y};
            float top = h * 0.76f, bottom = h * 0.4f;
            r.Quad(Project(at, top),
                   Project(end, top),
                   Project(end, bottom),
                   Project(at, bottom),
                   {0.045f, 0.08f, 0.075f});
            r.Triangle(
                Project(at, bottom),
                Project(end, bottom),
                Project(east ? Vec2{at.x, at.y + length * 0.3f} : Vec2{at.x + length * 0.3f, at.y},
                        bottom + 0.28f),
                {0.30f, 0.43f, 0.39f});
            r.Line(Project(at, top), Project(at, top - 0.18f), 1, {0.63f, 0.64f, 0.5f});
        };
        if (h > 1.8f)
        {
            for (float x = 0.55f; x < w - 0.6f; x += 1.2f)
                window({p.x + x, p.y + d + 0.005f}, false, 0.58f);
            for (float y = 0.55f; y < d - 0.6f; y += 1.2f)
                window({p.x + w + 0.005f, p.y + y}, true, 0.58f);
        }
        for (int i = 0; i < 4; ++i)
        {
            float x = p.x + w * (0.12f + 0.22f * i);
            Vec2 top = Project({x, p.y + d + 0.015f}, h),
                 end = Project({x + 0.12f, p.y + d + 0.015f}, h * 0.38f);
            r.Line(top, end, 1.5f, {0.23f, 0.31f, 0.17f});
            for (int leaf = 0; leaf < 4; ++leaf)
            {
                float t = leaf / 4.0f;
                r.Ellipse({top.x + (end.x - top.x) * t + (leaf % 2 ? 3 : -3),
                           top.y + (end.y - top.y) * t},
                          3 * m_Scale / 28,
                          2 * m_Scale / 28,
                          {0.27f, 0.37f, 0.21f});
            }
        }
        // Uneven missing parapets, exposed slabs and deep fractures.
        r.Triangle(a,
                   {a.x + (b.x - a.x) * 0.28f, a.y + (b.y - a.y) * 0.28f},
                   {a.x + (e.x - a.x) * 0.2f, a.y + (e.y - a.y) * 0.2f},
                   {0.14f, 0.18f, 0.15f});
        for (int i = 0; i < 3; ++i)
        {
            float t = 0.2f + i * 0.27f;
            Vec2 crack{f.x + (e.x - f.x) * t, f.y + (e.y - f.y) * t};
            r.Line(crack, {crack.x - 4, crack.y + h * m_Scale * 0.4f}, 1, {0.16f, 0.21f, 0.18f});
        }
        for (int i = 0; i < 3; ++i)
            r.DrawModel(Renderer::Model::Stone,
                        Project({p.x + w * (i + 0.5f) / 3, p.y + d + 0.1f}),
                        m_Scale / 28 * (0.3f + ((v + i) % 3) * 0.12f));
    }

    void DrawObject(Renderer& r, const FieldObject& o)
    {
        if (o.shape == FieldShape::Chapter1Exit || o.shape == FieldShape::Chapter1ExitFloor)
        {
            const auto& part = WildernessExitParts[o.variation];
            r.ResourceMesh(
                part.name, Project(o.p, part.z), o.w * m_Scale, o.d * m_Scale, o.h * m_Scale);
            return;
        }
        const char* resource =
            o.shape == FieldShape::Building
                ? Architecture(SharedWorldMap().NearVillage(o.p), o.variation).name
            : o.shape == FieldShape::Pine                                     ? "Pine"
            : o.shape == FieldShape::RoundTree                                ? "RoundTree"
            : o.shape == FieldShape::Boulder || o.shape == FieldShape::Rubble ? "Rock"
            : o.shape == FieldShape::Grass                                    ? "Grass"
            : o.shape == FieldShape::Crates                                   ? "Crate"
            : o.shape == FieldShape::Floor                                    ? "Floor"
                                                                              : nullptr;
        if (resource)
        {
            bool tree = o.shape == FieldShape::Pine || o.shape == FieldShape::RoundTree;
            float w = tree ? 1.6f : o.w, d = tree ? 1.6f : o.d;
            Vec2 anchor = tree ? Vec2{o.p.x - (w - o.w) * 0.5f, o.p.y - (d - o.d) * 0.5f} : o.p;
            if (r.ResourceMesh(resource,
                               Project(anchor),
                               w * m_Scale,
                               d * m_Scale,
                               (std::max)(0.03f, o.h) * m_Scale))
            {
                return;
            }
        }
        Vec2 s = Project(o.p);
        float scale = m_Scale / 28;
        unsigned v = o.variation;
        if (o.shape == FieldShape::Pine || o.shape == FieldShape::RoundTree)
        {
            scale *= 1.2f;
            r.Ellipse({s.x + 8 * scale, s.y + 3 * scale},
                      20 * scale,
                      8 * scale,
                      {0.025f, 0.045f, 0.03f, 0.25f});
            r.Line(s, {s.x, s.y - o.h * m_Scale * 0.8f}, 5 * scale, {0.29f, 0.24f, 0.17f});
            float h = o.h * m_Scale;
            if (o.shape == FieldShape::Pine)
            {
                for (int layer = 0; layer < 3; ++layer)
                {
                    float half = (26 - layer * 5) * scale, top = s.y - h + layer * 16 * scale,
                          bottom = top + 38 * scale;
                    r.Triangle({s.x, top},
                               {s.x - half, bottom},
                               {s.x + half, bottom},
                               {0.13f + layer * 0.025f, 0.26f + layer * 0.025f, 0.17f});
                    r.Triangle({s.x, top},
                               {s.x - half, bottom},
                               {s.x - 2 * scale, bottom},
                               {0.22f, 0.35f + layer * 0.012f, 0.21f});
                }
            }
            else
            {
                r.Ellipse({s.x, s.y - h * 0.66f}, 29 * scale, 27 * scale, {0.14f, 0.27f, 0.18f});
                r.Ellipse({s.x - 12 * scale, s.y - h * 0.81f},
                          20 * scale,
                          21 * scale,
                          {0.24f, 0.36f, 0.21f});
                r.Ellipse({s.x + 10 * scale, s.y - h * 0.84f},
                          23 * scale,
                          22 * scale,
                          {0.29f, 0.40f, 0.23f});
                r.Ellipse({s.x + 2 * scale, s.y - h * 0.96f},
                          19 * scale,
                          15 * scale,
                          {0.34f, 0.43f, 0.26f});
            }
        }
        else if (o.shape == FieldShape::Building || o.shape == FieldShape::Wall)
        {
            Color shade{0.35f + (v % 3) * 0.015f, 0.39f + (v % 4) * 0.012f, 0.32f};
            if (o.shape == FieldShape::Wall)
            {
                Block(r, o.p, o.w, o.d, o.h, shade, true, v);
            }
            else
            {
                // A closed ruin has a solid rubble core and a jagged, roofless shell.
                Block(r, o.p, o.w, o.d, 0.55f, {0.24f, 0.28f, 0.24f});
                Vec2 a = Project({o.p.x + 0.7f, o.p.y + 0.7f}, 0.58f);
                Vec2 b = Project({o.p.x + o.w - 0.6f, o.p.y + 0.9f}, 0.58f);
                Vec2 c = Project({o.p.x + o.w - 1, o.p.y + o.d - 0.6f}, 0.58f);
                Vec2 d = Project({o.p.x + 0.8f, o.p.y + o.d - 0.9f}, 0.58f);
                r.Quad(a, b, c, d, {0.11f, 0.16f, 0.14f});
                r.Line(a, c, 3 * scale, {0.34f, 0.28f, 0.21f});
                // Sort the shell as a whole; drawing four sides per panel lets later
                // rear panels incorrectly paint over already drawn front panels.
                std::vector<FieldObject> walls;
                for (int panel = 0; panel < 3; ++panel)
                {
                    float w = o.w / 3, d = (o.d - 0.5f) / 3;
                    float h = o.h * (0.48f + ((v + panel * 3) % 5) * 0.13f);
                    walls.push_back({{o.p.x + panel * w, o.p.y},
                                     FieldShape::Wall,
                                     w,
                                     0.25f,
                                     h,
                                     v + panel,
                                     true});
                    walls.push_back({{o.p.x, o.p.y + 0.25f + panel * d},
                                     FieldShape::Wall,
                                     0.25f,
                                     d,
                                     h * 0.82f,
                                     v + panel,
                                     true});
                    walls.push_back({{o.p.x + panel * w, o.p.y + o.d - 0.25f},
                                     FieldShape::Wall,
                                     w,
                                     0.25f,
                                     h * 0.68f,
                                     v + panel,
                                     true});
                    walls.push_back({{o.p.x + o.w - 0.25f, o.p.y + 0.25f + panel * d},
                                     FieldShape::Wall,
                                     0.25f,
                                     d,
                                     h * 0.72f,
                                     v + panel,
                                     true});
                }
                std::stable_sort(walls.begin(),
                                 walls.end(),
                                 [](const FieldObject& a, const FieldObject& b)
                                 {
                                     return a.p.x + a.p.y + (a.w + a.d) * 0.5f <
                                            b.p.x + b.p.y + (b.w + b.d) * 0.5f;
                                 });
                for (const auto& wall : walls)
                {
                    Block(r, wall.p, wall.w, wall.d, wall.h, shade, true, wall.variation);
                }
            }
        }
        else if (o.shape == FieldShape::Floor || o.shape == FieldShape::Chapter1ExitFloor)
            r.Surface(Project(o.p),
                      Project({o.p.x + o.w, o.p.y}),
                      Project({o.p.x + o.w, o.p.y + o.d}),
                      Project({o.p.x, o.p.y + o.d}),
                      {0.43f, 0.43f, 0.34f},
                      3,
                      o.w,
                      o.d);
        else if (o.shape == FieldShape::Crates)
        {
            for (int i = 0; i < 3; ++i)
                r.DrawModel(Renderer::Model::Crate,
                            {s.x + (i - 1) * 10 * scale, s.y - (i == 1 ? 13 : 0) * scale},
                            scale * (0.5f + (v + i) % 3 * 0.09f));
        }
        else if (o.shape == FieldShape::Grass)
            for (int i = 0; i < 3; ++i)
                r.DrawModel(Renderer::Model::Plant,
                            {s.x + (i - 1) * 7 * scale, s.y + (i % 2) * 3 * scale},
                            scale * 0.45f);
        else if (o.shape == FieldShape::Boulder)
            r.DrawModel(Renderer::Model::Stone, s, scale * (1.2f + o.h));
        else
        {
            r.DrawModel(Renderer::Model::Stone, s, scale * 0.6f);
            r.Line({s.x - 7 * scale, s.y},
                   {s.x + 9 * scale, s.y - 6 * scale},
                   3 * scale,
                   {0.42f, 0.37f, 0.28f});
        }
    }

    void DrawEntrance(Renderer& r, int i)
    {
        if (i == 0 || i >= 2)
        {
            return;
        }
        Vec2 p = SharedWorldMap().regions[i], s = Project(p);
        r.Ellipse(s, 35, 17, {0.87f, 0.70f, 0.30f, 0.32f});
        if (i == 0)
        {
            // The pen sits north of the shelter; the warehouse lies to the east.
            for (int post = 0; post < 5; ++post)
            {
                Vec2 q{p.x + post * 1.95f, p.y - 18};
                r.Line(Project(q), Project(q, 1.2f), 2, {0.41f, 0.48f, 0.43f});
            }
            r.Line(Project({p.x, p.y - 18}, 0.7f),
                   Project({p.x + 7.8f, p.y - 18}, 0.7f),
                   2,
                   {0.40f, 0.47f, 0.42f});
        }
        else
        {
            r.Line({s.x - 22, s.y}, {s.x - 22, s.y - 42}, 6, {0.48f, 0.44f, 0.32f});
            r.Line({s.x + 22, s.y}, {s.x + 22, s.y - 42}, 6, {0.48f, 0.44f, 0.32f});
            r.Line({s.x - 22, s.y - 42}, {s.x + 22, s.y - 42}, 7, {0.57f, 0.49f, 0.34f});
        }
        r.Text(s.x,
               s.y - 64,
               Journey().Visited(i + 1) ? ChapterTitle(i + 1) : L"???",
               {0.94f, 0.88f, 0.67f},
               0.7f,
               true);
        if (NearbyRegion() == i + 1)
        {
            DrawKeyIcon(r, {s.x, s.y - 85}, L"F");
        }
    }

    void DrawFox(Renderer& r)
    {
        Vec2 p = Project(position);
        r.Ellipse(p, 10 * m_Scale / 28, 4 * m_Scale / 28, {0.02f, 0.03f, 0.02f, 0.3f});
        r.Character(p,
                    m_Scale / 28 * 0.76f,
                    facing,
                    moving ? 1 + int(time * (m_Running ? 13 : 9)) % 7 : 0,
                    false,
                    Color(),
                    m_Running);
        m_Combat.DrawWeapon(r, p, m_Scale / 28);
    }

    void DrawHud(Renderer& r)
    {
        r.Rect(14, 14, 230, 190, {0.06f, 0.10f, 0.09f, 0.92f});
        r.Text(28, 25, L"야생 지대", {0.92f, 0.85f, 0.63f}, 0.85f);
        auto mini = [](Vec2 p)
        {
            return Vec2{129 + ((p.x - 30) / 194 - (p.y - 24) / 276) * 104,
                        65 + ((p.x - 30) / 194 + (p.y - 24) / 276) * 61};
        };
        const auto& map = SharedWorldMap();
        r.Quad(mini({30, 24}),
               mini({224, 24}),
               mini({224, 300}),
               mini({30, 300}),
               {0.035f, 0.05f, 0.045f});
        for (int y = 0; y < WorldMap::Height; y += 2)
            for (int x = 0; x < WorldMap::Width; x += 2)
            {
                if (!map.InPlayableArea({x + 0.5f, y + 0.5f}) ||
                    !m_Explored[y * WorldMap::Width + x])
                    continue;
                r.Quad(mini({float(x), float(y)}),
                       mini({x + 2.0f, float(y)}),
                       mini({x + 2.0f, y + 2.0f}),
                       mini({float(x), y + 2.0f}),
                       WorldMap::Tint(map.At(x, y)));
            }
        for (int i = 0; i < 2; ++i)
            if (m_Explored[int(map.regions[i].y) * WorldMap::Width + int(map.regions[i].x)])
                r.Ellipse(mini(map.regions[i]), 3, 2, {0.97f, 0.76f, 0.31f});
        r.Ellipse(mini(position), 3, 3, {1, 1, 1});
        for (int i = 0; i < int(map.villages.size()); ++i)
        {
            Vec2 c = map.villages[i].center;
            if (m_Explored[int(c.y) * WorldMap::Width + int(c.x)])
            {
                Vec2 marker = mini(c);
                r.Rect(marker.x - 3, marker.y - 3, 6, 6, {0.45f, 0.85f, 0.8f});
            }
        }
        journal.Refresh();
        if (journal.Accepted(journal.tracked))
        {
            r.Rect(14, 212, 230, 120, {0.06f, 0.10f, 0.09f, 0.92f});
            float lineY = 220;
            for (const auto& title : r.WrapText(journal.Title(journal.tracked), 202, 0.75f))
            {
                r.Text(28, lineY, title, {0.96f, 0.83f, 0.48f}, 0.75f);
                lineY += 21;
            }
            auto rows = r.WrapText(journal.Condition(journal.tracked), 202, 0.65f);
            for (size_t i = 0; i < rows.size(); ++i)
            {
                r.Text(28, lineY + i * 20, rows[i], Color(), 0.65f);
            }
            r.Text(28,
                   310,
                   journal.guidance ? L"Q 퀘스트 · V 안내 끄기" : L"Q 퀘스트 · V 안내 켜기",
                   Color(),
                   0.6f);
        }
        if (!journal.guidance && !DialogueActive() && CanAct() && SharedWorldMap().trailQuest &&
            !SharedWorldMap().bridgeRepaired && Visible({163, 120}, 0))
        {
            float phase = std::fmod(time, 1.6f) / 1.6f;
            r.Ellipse(Project({163, 120}),
                      30 + phase * 20,
                      15 + phase * 10,
                      {1, 0.82f, 0.25f, (1 - phase) * 0.45f});
        }
        if (journal.guidance && !DialogueActive() && CanAct())
        {
            DrawQuestGuidance(r);
        }
        if (Journey().dashUnlocked)
        {
            Vec2 staminaCenter{m_Width - 286.0f, 41};
            r.Ellipse(staminaCenter, 26, 26, {0.08f, 0.10f, 0.08f, 0.95f});
            for (int segment = 0; segment < 64; ++segment)
            {
                float a = -1.5707963f + segment * 6.2831853f / 64;
                float b = a + 6.2831853f / 64;
                Color color = segment < stamina.value * 64 / 100 ? Color(1, 0.82f, 0.18f)
                                                                 : Color(0.25f, 0.25f, 0.13f);
                r.Line({staminaCenter.x + std::cos(a) * 21, staminaCenter.y + std::sin(a) * 21},
                       {staminaCenter.x + std::cos(b) * 21, staminaCenter.y + std::sin(b) * 21},
                       5,
                       color);
            }
            r.Text(staminaCenter.x,
                   staminaCenter.y,
                   std::to_wstring(int(stamina.value)),
                   {1, 0.87f, 0.36f},
                   0.65f,
                   true,
                   true);
        }
        if (!DialogueActive() && CanAct())
        {
            int target = NearbyQuestTarget();
            if (target >= 0)
            {
                Vec2 hint = Project(QuestTargetPosition(target));
                hint.y -= target < 2 ? 90 : 40;
                DrawKeyIcon(r, hint, L"F");
            }
        }
        if (CurrentVillage() >= 0)
        {
            r.Text(m_Width * 0.5f,
                   24,
                   WorldMap::VillageTitle(CurrentVillage()),
                   {0.94f, 0.85f, 0.6f},
                   0.9f,
                   true);
        }
        if (Journey().attackUnlocked)
        {
            r.Rect(m_Width - 250.0f, 14, 236, 52, {0.06f, 0.10f, 0.09f, 0.92f});
            r.Text(m_Width - 132.0f,
                   30,
                   L"HP " + std::to_wstring(m_Combat.stats.hp) + L" / " +
                       std::to_wstring(m_Combat.stats.maxHp),
                   {0.95f, 0.9f, 0.75f},
                   0.8f,
                   true,
                   true);
            r.Rect(m_Width - 238.0f, 48, 212, 8, {0.18f, 0.1f, 0.09f});
            r.Rect(m_Width - 238.0f,
                   48,
                   212.0f * m_Combat.stats.hp / m_Combat.stats.maxHp,
                   8,
                   {0.65f, 0.23f, 0.16f});
        }
        if (m_Combat.noticeTime > 0)
            r.Text(m_Width * 0.5f, m_Height - 68.0f, m_Combat.notice, {0.95f, 0.8f, 0.5f}, 0.8f, true);
        if (m_MerchantDialogue != MerchantDialogue::None)
        {
            const Color dialogBackground{0.025f, 0.05f, 0.04f, 0.97f};
            const Color dialogText{0.92f, 0.91f, 0.82f};
            float top = m_Height - 230.0f;
            r.Rect(24, top, m_Width - 48.0f, 210, dialogBackground);
            r.Text(48, top + 20, L"떠돌이 상인", {0.94f, 0.79f, 0.45f}, 1.1f);
            bool offer = m_MerchantDialogue == MerchantDialogue::Offer;
            std::wstring message = offer
                                       ? L"이봐, 회복약 필요해? 물건 몇 개만 구해다 주면 바꿔줄 "
                                         L"수 있어. 회복약 하나에 고철 다섯 개와 크리처 가죽 세 개야."
                                       : m_MerchantReply;
            auto rows = r.WrapText(L"\"" + message + L"\"", m_Width - 136.0f, 0.95f);
            for (size_t i = 0; i < rows.size(); ++i)
            {
                r.Text(48, top + 62 + i * 28, rows[i], dialogText, 0.95f);
            }
            if (offer)
            {
                for (int i = 0; i < 2; ++i)
                {
                    float y = MerchantChoicesTop() + 16 + i * 48;
                    r.Rect(m_Width - 212.0f, y, 164, 38, dialogBackground);
                    r.Text(m_Width - 130.0f,
                           y + 19,
                           i == 0 ? L"거래한다" : L"거래하지 않는다",
                           dialogText,
                           0.8f,
                           true,
                           true);
                }
            }
        }
        else if (DialogueActive())
        {
            static const wchar_t* lines[] = {L"'이렇게까지 멀리는 처음 나와보는데...'",
                                             L"'바깥은 정말 넓네. 어디로 가야 할지 모르겠어...'",
                                             L"'일단 지도에 그려진 길을 따라가 볼까?'"};
            float top = m_Height - 180.0f;
            r.Rect(24, top, m_Width - 48.0f, 160, {0.025f, 0.05f, 0.04f, 0.97f});
            r.Text(48,
                   top + 22,
                   m_VillageLines.empty() ? L"여우" : m_VillageLines[m_VillagePage].name,
                   {0.94f, 0.79f, 0.45f},
                   1.1f);
            static const wchar_t* dashLines[] = {
                L"'그나저나 거점 바깥은 정말 넓네. 세상이 이렇게나 넓었다니...'",
                L"'날이 저물기 전까지 지도에 표시된 곳까지 가려면 부지런히 달려야겠어.'"};
            static const wchar_t* combatLines[] = {
                L"'이런, 야생 크리처야!'", L"'거점에서 가져온 도끼와 돌덩이로 공격해야겠어.'"};
            static const wchar_t* bossLines[] = {
                L"'저 크리처는 뭐야? 아까까진 없었는데...'",
                L"'다리를 수리하고 건너가려면 저 크리처를 쓰러뜨려야 할 것 같아.'",
                L"'다른 크리처보다 훨씬 강해 보여...싸우려면 준비가 필요할 것 같네.'"};
            static const wchar_t* healLines[] = {L"'이런, 크리처와 싸우면서 좀 다친 것 같아.'",
                                                 L"'회복약을 좀 챙겨와서 다행이네.'"};
            const wchar_t* line = m_Lesson == 1             ? dashLines[m_LessonPage]
                                  : m_Lesson == 2           ? combatLines[m_LessonPage]
                                  : m_Lesson == 3           ? healLines[m_LessonPage]
                                  : m_Lesson == 4           ? bossLines[m_LessonPage]
                                  : !m_QuestLine.empty()    ? m_QuestLine.c_str()
                                  : !m_VillageLines.empty() ? L""
                                                            : lines[m_IntroPage];
            std::wstring spoken =
                m_VillageLines.empty()
                    ? std::wstring(line)
                    : L"\"" + std::wstring(m_VillageLines[m_VillagePage].text) + L"\"";
            auto rows = r.WrapText(spoken, m_Width - 136.0f, 0.95f);
            for (size_t i = 0; i < rows.size(); ++i)
                r.Text(48, top + 62 + i * 28, rows[i], {0.92f, 0.91f, 0.82f}, 0.95f);
        }
        if (CanAct())
        {
            Vec2 guide = Project(position);
            guide.y -= 95 * m_Scale / 28;
            const bool needsGear = Journey().attackUnlocked &&
                                   ((!m_MeleeUsed && !Journey().axeEquipped) ||
                                    (m_MeleeUsed && !m_RangedUsed && !Journey().stoneEquipped));
            if (needsGear || (m_HealingLesson && !m_HealingDone))
            {
                if (!needsGear && Journey().medicineEquipped)
                    DrawKeyIcon(r, guide, L"G");
                else
                {
                    DrawKeyIcon(r, {guide.x - 22, guide.y}, L"E");
                    DrawCursorGuide(r, {guide.x + 12, guide.y - 14});
                }
            }
            if (Journey().dashUnlocked && m_DashDistance < 6.0f)
            {
                DrawKeyIcon(r, guide, L"Shift", 64);
                guide.y -= 48;
            }
            if (Journey().attackUnlocked && !needsGear)
            {
                if (!m_MeleeUsed)
                {
                    DrawMouseGuide(r, {guide.x - (m_RangedUsed || !Journey().stoneEquipped ? 0.0f : 24.0f), guide.y});
                }
                if (!m_RangedUsed && Journey().stoneEquipped)
                {
                    DrawMouseGuide(r, {guide.x + (m_MeleeUsed ? 0.0f : 24.0f), guide.y}, true);
                }
            }
        }
        if (StoryStopped())
        {
            r.Rect(0, 0, float(m_Width), float(m_Height), {0, 0, 0, 1});
            r.Text(m_Width * 0.5f,
                   m_Height * 0.5f - 40,
                   L"이야기를 여기서 끝낼 수는 없다",
                   {0.94f, 0.86f, 0.68f},
                   1,
                   true,
                   true);
            r.Rect(m_Width * 0.5f - 140, m_Height * 0.5f + 15, 280, 50, {0.23f, 0.31f, 0.22f});
            r.Text(m_Width * 0.5f,
                   m_Height * 0.5f + 40,
                   L"다시 이야기를 이어간다",
                   Color(),
                   0.9f,
                   true,
                   true);
            return;
        }
        if (m_Arrived)
        {
            r.Rect(0, 0, float(m_Width), float(m_Height), {0.02f, 0.035f, 0.03f, 0.96f});
            r.Text(m_Width * 0.5f,
                   m_Height * 0.45f,
                   L"새로운 여정의 문턱",
                   {0.94f, 0.83f, 0.58f},
                   1.3f,
                   true);
            r.Text(m_Width * 0.5f,
                   m_Height * 0.55f,
                   L"다리를 건넜습니다. 이번 이야기는 여기까지입니다.",
                   Color(),
                   0.85f,
                   true);
            r.Text(m_Width * 0.5f, m_Height * 0.64f, L"ESC로 메뉴 열기", Color(), 0.7f, true);
        }
    }

    float TestNpcPhase(int index) const
    {
        return std::fmod(m_TestNpcTime + index * 4.0f, 16.0f);
    }

    const char* TestNpcState(int index) const
    {
        float phase = TestNpcPhase(index);
        return phase < 4 ? "대기" : phase < 8 ? "이동 중" : phase < 12 ? "휴식" : "이동 중";
    }

    Vec2 TestNpcPosition(int index) const
    {
        float phase = TestNpcPhase(index);
        float offset = phase < 4    ? 0
                       : phase < 8  ? (phase - 4) * 0.5f
                       : phase < 12 ? 2
                                    : (16 - phase) * 0.5f;
        return {5.0f + index * 5 + offset, 7.0f + index * 2};
    }

    void DrawTestNpc(Renderer& r, int index)
    {
        if (region != 2 || !m_TestNpcsCreated)
        {
            return;
        }
        Vec2 p = Project(TestNpcPosition(index));
        float scale = m_Scale / 28;
        r.Ellipse(p, 10 * scale, 4 * scale, {0.02f, 0.03f, 0.02f, 0.3f});
        r.DrawModel(Renderer::Model::Rose, p, 0.76f * scale);
        r.Text(p.x,
               p.y - 78 * scale,
               L"테스트 NPC " + std::to_wstring(index + 1),
               {0.94f, 0.84f, 0.57f},
               0.65f,
               true);
    }

    void DrawRegionCharacters(Renderer& r)
    {
        std::vector<int> order{-1};
        if (region == 2 && m_TestNpcsCreated)
        {
            order.push_back(0);
            order.push_back(1);
        }
        std::stable_sort(order.begin(),
                         order.end(),
                         [&](int a, int b)
                         {
                             Vec2 pa = a < 0 ? m_RegionPosition : TestNpcPosition(a);
                             Vec2 pb = b < 0 ? m_RegionPosition : TestNpcPosition(b);
                             return pa.x + pa.y < pb.x + pb.y;
                         });
        for (int index : order)
        {
            if (index < 0)
            {
                DrawRegionFox(r);
            }
            else
            {
                DrawTestNpc(r, index);
            }
        }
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
        r.Character(Project(m_RegionPosition),
                    0.76f,
                    facing,
                    moving ? 1 + int(time * (m_Running ? 13 : 9)) % 7 : 0,
                    false,
                    Color(),
                    m_Running);
    }

    void DrawRegionHud(Renderer& r)
    {
        r.Text(m_Width * 0.5f, 40, ChapterTitle(region), {0.95f, 0.86f, 0.65f}, 1.1f, true);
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
        DrawRegionCharacters(r);
        r.FinishWorld(time);
        DrawRegionHud(r);
        r.Flush();
    }
};

inline void Wilderness::VillageDialogue(int kind)
{
    m_VillagePage = 0;
    m_VillageFinish = kind;
    moving = m_Running = false;
    switch (kind)
    {
    case 1:
        m_VillageLines = {
            {L"주민", L"어떡하지..."},
            {L"여우", L"왜 그러시나요?"},
            {L"주민",
             L"마을에 음식이 다 떨어져서 숲으로 재료를 구하러 가야 하는데, 크리처가 너무 많아서 갈 "
             L"수가 없어요..."},
            {L"여우", L"그렇군요..."},
            {L"주민", L"통나무 껍질이라도 벗겨 먹어야 하나..."},
            {L"여우",
             L"혹시 제가 이 주변의 크리처를 없애면 그 통나무를 주실 수 있나요? 제가 통나무가 "
             L"필요해서..."},
            {L"주민",
             L"아... 좋아요! 이 근처의 크리처를 10마리 정도만 없애주시면 이 통나무를 드릴게요."}};
        break;
    case 2:
        m_VillageLines = {
            {L"주민", L"대체 어딜 간 거야..."},
            {L"여우", L"무슨 일이신가요?"},
            {L"주민", L"그게... 우리 손주가 마을 바깥으로 몰래 놀러 나간 모양이라..."},
            {L"주민", L"아..."},
            {L"주민",
             L"저번에도 마을 근처의 폐허에서 로프로 위험하게 놀다가 들켜서 엄청 혼났으면서..."},
            {L"여우", L"저, 제가 손주분을 찾아올까요?"},
            {L"주민", L"그래주면 정말 고맙지! 우리 손주는 '레오'라고 하네, 부탁 좀 하겠네..."}};
        break;
    case 3:
        m_VillageLines = {
            {L"여우", L"네가 물버들 마을에 사는 '레오' 맞니?"},
            {L"레오", L"네... 그런데 누구세요?"},
            {L"여우", L"너희 할아버지가 널 찾아달라고 하셨어, 네가 걱정된다셔."},
            {L"레오", L"그게, 저도 금방 돌아가려고 했는데... 주변의 크리처들 때문에..."},
            {L"여우", L"그랬구나. 걱정하지 마, 내가 데려다줄게."}};
        break;
    case 4:
        m_VillageLines = {
            {L"여우", L"다 됐어요. 이제 마을 주변을 안전하게 돌아다닐 수 있을 거예요."},
            {L"주민", L"감사합니다! 이건 답례예요."}};
        break;
    case 5:
        m_VillageLines = {{L"주민", L"레오!"},
                          {L"레오", L"할아버지..."},
                          {L"주민", L"위험하게 뭐 하는 짓이냐! 큰일이라도 난 줄 알고 걱정했잖아!"},
                          {L"레오", L"죄송해요..."},
                          {L"주민", L"정말 감사합니다, 어떻게 보답을 해야 할지..."},
                          {L"여우", L"아, 괜찮습니다. 뭔가를 바라고 한 일이 아닌걸요."},
                          {L"주민", L"그래도..."},
                          {L"여우",
                           L"아, 그러면 마을에 있던 로프를 주실 수 있을까요? 아까 지나가다 본 "
                           L"건데, 제가 로프가 필요해서요."},
                          {L"주민", L"그럼요! 당연히 드려야죠."}};
        break;
    case 6:
        m_VillageLines = {{L"주민", L"마을 주변의 크리처를 10마리 없애주시면 통나무를 드릴게요."}};
        break;
    case 7:
        m_VillageLines = {{L"주민", L"레오를 데리고 돌아와 주게. 부탁하네..."}};
        break;
    }
}
