#pragma once
#include "Renderer.h"
#include "SceneGraph.h"
#include "MonitoringState.h"
#include "InventoryPanel.h"
#include <vector>
#include <string>

class Chapter1
{
public:
    SceneGraph& Scene()
    {
        return m_Scene;
    }

    Chapter1();
    ~Chapter1();
    void StopSound();
    void Update(float dt, const bool* keys);
    void Interact();
    void AdvanceDialogue();

    bool CanOpenInventory() const
    {
        return m_InventoryUnlocked && !DialogueActive() && m_Quest != Quest::Complete &&
               m_Quest != Quest::Breaking;
    }

    void OnInventoryOpened()
    {
        m_InventoryLearned = true;
    }

    InventoryStatus Status() const
    {
        InventoryStatus result;
        result.attack = result.defense = 0;
        result.skillCount = 1;
        result.showSampleEffect = false;
        if (!m_Deposited)
        {
            result.items[3] = m_HasFood ? 1 : 0;
            result.items[4] = m_HasSupplies ? 1 : 0;
        }
        result.equipTutorial = m_EquipHintActive && !Journey().axeEquipped;
        result.items[8] = m_HasAxe ? 1 : 0;
        result.mapPieces = m_HasMap ? 1u : 0u;
        return result;
    }

    bool DialogueActive() const
    {
        return m_Dialogue != Dialogue::None;
    }

    std::string MonitoringQuest() const
    {
        switch (m_Quest)
        {
        case Quest::NotAccepted:
            return "장미와 대화하기";
        case Quest::Collecting:
            return "식료품과 생필품 수집하기";
        case Quest::Returning:
            return "물자 보관하러 돌아가기";
        case Quest::FollowingSound:
            return "이상한 소리 따라가기";
        case Quest::InspectingMap:
            return "크리처와 지도 조사하기";
        case Quest::ReturningHome:
            return m_Deposited ? "장미에게 말 걸기" : "거점에 물자 보관하기";
        case Quest::Leaving:
            return "모험 떠나기";
        case Quest::Complete:
            return "챕터 1 완료";
        }
        return "";
    }

    MonitoringStage Monitoring() const
    {
        MonitoringStage stage;
        stage.id = 1;
        stage.name = "모험의 시작";
        stage.loaded = true;
        bool talking = m_Dialogue == Dialogue::Intro || m_Dialogue == Dialogue::Argument;
        stage.npcs.push_back({"rose", "장미", talking ? "대화 중" : "대기"});
        stage.monsters = int(m_Creatures.size()) + (m_SpeakerSpawned && !m_CreatureDead ? 1 : 0);
        return stage;
    }

    void Draw(Renderer& renderer, int width, int height);

    bool ReadyForChapter2() const
    {
        return m_Quest == Quest::Complete && m_DepartureTime >= 1.2f;
    }

private:
    SceneGraph m_Scene;
    enum class Dialogue
    {
        None,
        Intro,
        Observation,
        Supplies,
        Sound,
        Encounter,
        Map,
        ReturnReminder,
        BoundaryReminder,
        Argument,
        TakeAxe
    };

    struct DialogueLine
    {
        const wchar_t* speaker;
        const wchar_t* text;
        bool creatureDies = false;
        bool thought = false;
    };

    Dialogue m_Dialogue = Dialogue::Intro;
    int m_DialoguePage = 0;
    bool m_SpeakerSpawned = false;
    bool m_CreatureDead = false, m_HasMap = false, m_Deposited = false;
    float m_DepartureTime = 0;
    float m_EntranceTime = 0;
    float m_WarmedScale = 0;
    float m_MovePracticeDistance = 0;
    bool m_MoveHintActive = false;
    bool m_InventoryUnlocked = false;
    bool m_InventoryLearned = false;
    const std::wstring m_MapName = L"여우와 장미의 거점";
    static constexpr float GroundScale = 1.2f;
    Actor& m_RoseActor = m_Scene.Root().CreateChild<Actor>("Rose", Vec2{6, 33});
    Actor& m_SpeakerActor = m_Scene.Root().CreateChild<Actor>("Speaker", Vec2{35.5f, 32.7f});
    Actor& m_ExitActor = m_Scene.Root().CreateChild<Actor>("Departure", Vec2{1.6f, 25.5f});
    Vec2& m_Rose = m_RoseActor.LocalPosition();
    Vec2& m_Speaker = m_SpeakerActor.LocalPosition();
    Vec2& m_Exit = m_ExitActor.LocalPosition();
    const std::vector<DialogueLine>& DialogueLines() const;
    void StartDialogue(Dialogue dialogue);
    void UpdateStory(float dt);
    bool ReturnBlocked(Vec2 p) const;
    bool m_ReturnReminderShown = false;
    bool m_BoundaryReminderShown = false;
    bool m_EquipHintActive = false, m_EquipLearned = false;
    bool m_HasAxe = false, m_BarricadeBroken = false, m_WorldDrawing = false;
    float m_BreakTime = 0;
    Vec2 m_WeaponRack{7, 31.6f}, m_Gate{2.7f, 25.5f};
    Vec2 m_DepartureStart;
    void DrawMinimap(Renderer& r);
    void DrawObjectiveMarkers(Renderer& r, bool labels);
    bool DrawStoryUI(Renderer& r);
    void DrawRose(Renderer& r);
    void DrawSpeaker(Renderer& r);
    const wchar_t* Objective() const;
    float m_SoundTimer = 0;
    void PlaySoundCue();

    // One observation room beside the only northbound passage.
    struct RoomBounds
    {
        float left, top, right, bottom;
    };

    RoomBounds m_Observation{17, 1, 24, 8};

    struct Box : Actor
    {
        Box(float x,
            float y,
            float width,
            float depth,
            float height,
            Color tint,
            bool collision,
            int model)
            : Actor("Prop", {x, y}), w(width), d(depth), h(height), color(tint), solid(collision),
              kind(model)
        {
        }

        RenderFootprint Footprint() const override
        {
            return {w, d, h, true};
        }

        float w, d, h;
        Color color;
        bool solid;
        int kind;
    };

    struct Plant : Actor
    {
        Plant(float x, float y, float scale) : Actor("Plant", {x, y}), size(scale)
        {
        }

        float size;
    };

    struct Creature : Actor
    {
        Creature(Vec2 at, Vec2 origin, float animation, float direction, bool alerted)
            : Actor("Creature", at), home(origin), phase(animation), heading(direction),
              alert(alerted)
        {
        }

        Vec2 home;
        float phase = 0, heading = 0;
        bool alert = false;
        bool returning = false;
        float upright = 1;
        bool bear = false;
    };

    ActorGroup<Creature>& m_Creatures =
        m_Scene.Root().CreateChild<ActorGroup<Creature>>("Creatures");
    float m_Time = 0;
    int m_Facing = 0;
    bool m_Moving = false;
    void UpdateCreatures(float dt);
    void UpdateCamera(float dt);
    bool PlantClear(const Plant& plant) const;
    void DrawBaseFloor(Renderer& r);
    void DrawCreature(Renderer& r, const Creature& creature);
    void DrawShadows(Renderer& r);
    void DrawAtmosphere(Renderer& r);
    enum class Quest
    {
        NotAccepted,
        Collecting,
        Returning,
        FollowingSound,
        InspectingMap,
        ReturningHome,
        Leaving,
        Breaking,
        Complete
    };
    ActorGroup<Box>& m_Boxes = m_Scene.Root().CreateChild<ActorGroup<Box>>("Boxes");
    ActorGroup<Plant>& m_Plants = m_Scene.Root().CreateChild<ActorGroup<Plant>>("Plants");
    Actor& m_PlayerActor = m_Scene.Root().CreateChild<Actor>("Fox", Vec2{7, 35});
    Vec2& m_Player = m_PlayerActor.LocalPosition();
    Vec2 m_Camera{7, 35};
    bool m_CameraReturning = false;
    Actor& m_StorageActor = m_Scene.Root().CreateChild<Actor>("Storage", Vec2{4.6f, 34});
    Actor& m_FoodActor = m_Scene.Root().CreateChild<Actor>("Food", Vec2{38, 5});
    Actor& m_SuppliesActor = m_Scene.Root().CreateChild<Actor>("Supplies", Vec2{14.5f, 4.5f});
    Vec2& m_Storage = m_StorageActor.LocalPosition();
    Vec2& m_Food = m_FoodActor.LocalPosition();
    Vec2& m_Supplies = m_SuppliesActor.LocalPosition();
    void InitializeScene();
    void DrawTerrain(Renderer& r);
    void DrawPlacedObject(Renderer& r, int type);
    void DrawEffects(Renderer& r);
    Quest m_Quest = Quest::NotAccepted;
    bool m_HasFood = false, m_HasSupplies = false, m_Moved = false;
    bool m_SuppliesCollectedLast = false;
    bool m_EncounterSeen = false;
    float m_Elapsed = 0, m_ToastTime = 8, m_Idle = 0, m_Walk = 0;
    std::wstring m_Toast = L"장미와 함께 지내는 거점 · 오늘의 물자를 준비하세요.";
    int m_Width = 1280, m_Height = 800;
    float m_Scale = 30;
    void AddBox(
        float x, float y, float w, float d, float h, Color color, bool solid = true, int kind = 0);
    void Building(float x, float y, float w, float d);
    bool Blocked(Vec2 point, float radius = 0.28f, bool enclosedActor = false) const;
    void BuildEnclosures();
    bool ClearLine(Vec2 from, Vec2 to, int ignoreKind = -1) const;
    Vec2 TargetRadii(int target, float expansion = 1.4f) const;
    bool WithinTargetRange(int target) const;
    int Target() const;
    Vec2 TargetPosition(int target) const;
    void Notify(const std::wstring& text);
    Vec2 Project(float x, float y, float z = 0) const;
    void Ground(Renderer& r, float x, float y, float w, float d, Color c);
    void DrawBox(Renderer& r, const Box& b);
    void DrawPlant(Renderer& r, const Plant& plant);
    void Person(Renderer& r, Vec2 p, bool player);
    void DrawUI(Renderer& r);
};
