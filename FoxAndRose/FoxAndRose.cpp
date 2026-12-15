/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/
#include "stdafx.h"
#include "Renderer.h"
#include "Profiler.h"
#define FAR_ACTOR_SCENE
#include "BookMenu.h"
#include "Chapter1.h"
#include "Chapter2.h"
#include "Wilderness.h"
#include "MonitoringServer.h"
#include "Dependencies/freeglut.h"
#include <windows.h>
#include <memory>
#include <chrono>
#include <algorithm>
#include <iterator>
#include <iostream>

namespace
{
enum class Screen
{
    Main,
    Playing,
    Paused,
    Inventory,
    Quest
};
Screen screen = Screen::Main;
BookMenu bookMenu;
BookMenu::Action pendingBookAction = BookMenu::Action::None;
SceneGraph applicationScene;
Actor& menuActor = applicationScene.Root().CreateChild<Actor>("BookMenu");
Actor& chapter1Actor = applicationScene.Root().CreateChild<Actor>("Chapter1");
Actor& chapter2Actor = applicationScene.Root().CreateChild<Actor>("Chapter2");
Actor& inventoryActor = applicationScene.Root().CreateChild<Actor>("Inventory");
Actor& questActor = applicationScene.Root().CreateChild<Actor>("QuestJournal");
Actor& pauseActor = applicationScene.Root().CreateChild<Actor>("Pause");
Actor& wildernessActor = applicationScene.Root().CreateChild<Actor>("Wilderness");
MonitoringServer monitoringServer;
InventoryViewState inventoryView;
std::unique_ptr<Renderer> renderer;
std::unique_ptr<Chapter1> chapter1;
std::unique_ptr<Chapter2> chapter2;
std::unique_ptr<Wilderness> wilderness;
bool sessionStarted = false;
bool keys[256] = {};
int width = 1280, height = 800;
int mouseX = -1, mouseY = -1;
HWND gameWindow = nullptr;
auto previous = std::chrono::steady_clock::now();

struct Button
{
    float x, y, w, h;

    bool Contains(int px, int py) const
    {
        return px >= x && px <= x + w && py >= y && py <= y + h;
    }
};

Button MainButton()
{
    return {width * 0.5f - 140, height * 0.5f + 28, 280, 54};
}

bool CanSkipChapter1()
{
    return chapter1 && Journey().activeRegion == 1;
}

bool CanSkipMaterials()
{
    return !chapter1 && !chapter2 && wilderness && wilderness->region == 0 &&
           !SharedWorldMap().bridgeRepaired &&
           (SharedWorldMap().timber < 3 || SharedWorldMap().rope < 2);
}

Button SkipButton()
{
    return {width * 0.5f - 140, height * 0.5f + 94, 280, 54};
}

void ResetInput()
{
    std::fill(std::begin(keys), std::end(keys), false);
    previous = std::chrono::steady_clock::now();
}

unsigned char Normalize(unsigned char key)
{
    return key >= 'A' && key <= 'Z' ? static_cast<unsigned char>(key - 'A' + 'a') : key;
}

void Close()
{
    monitoringServer.Stop();
    chapter1.reset();
    chapter2.reset();
    wilderness.reset();
    renderer.reset();
}

void DrawButton(Button b, const wchar_t* label)
{
    bool hover = b.Contains(mouseX, mouseY);
    renderer->Rect(
        b.x, b.y, b.w, b.h, hover ? Color(0.28f, 0.36f, 0.27f) : Color(0.13f, 0.2f, 0.17f));
    renderer->Rect(b.x, b.y, 3, b.h, {0.8f, 0.67f, 0.4f});
    renderer->Text(b.x + b.w * 0.5f, b.y + b.h * 0.5f, label, {0.94f, 0.89f, 0.73f}, 1, true, true);
}

InventoryStatus CurrentStatus()
{
    InventoryStatus status = chapter2   ? chapter2->Status()
                             : chapter1 ? chapter1->Status()
                                        : wilderness->Status();
    status.items[8] = (status.items[8] || Journey().axeOwned) ? 1 : 0;
    status.meleeEquipped = Journey().axeEquipped && status.items[8] > 0;
    status.rangedEquipped = Journey().stoneEquipped && status.items[0] > 0;
    status.healingEquipped = Journey().medicineEquipped && status.items[1] > 0;
    InventorySlots(status);
    status.skillsUnlocked[0] = Journey().dashUnlocked;
    return status;
}

void EnterChapter(int chapter, bool debugEntry = false)
{
    if (sessionStarted && !Journey().CanLeave() && Journey().activeRegion != chapter &&
        !(debugEntry && DebugChapterBookmarks))
    {
        return;
    }
    if (sessionStarted && Journey().activeRegion == chapter)
    {
        screen = Screen::Playing;
        ResetInput();
        return;
    }
    chapter1.reset();
    chapter2.reset();
    if (!wilderness)
    {
        wilderness.reset(new Wilderness());
    }
    Journey().Enter(chapter);
    sessionStarted = true;
    if (chapter == 1)
    {
        chapter1.reset(new Chapter1());
    }
    else
    {
        wilderness->EnterRegion(chapter);
    }
    screen = Screen::Playing;
    inventoryView = {};
    ResetInput();
}

void FinishChapter1()
{
    if (!chapter1)
    {
        return;
    }
    // Both normal completion and the debug shortcut grant the first map piece.
    Journey().mapPieces |= chapter1->Status().mapPieces | 1;
    Journey().axeEquipped = true;
    Journey().axeOwned = true; // Normal departure and debug skip both grant the axe.
    Journey().Complete(1);
    chapter1->StopSound();
    chapter1.reset();
    Journey().activeRegion = 0;
    wilderness->ReturnToField(1);
    screen = Screen::Playing;
    inventoryView = {};
    ResetInput();
}

void ConfigureApplicationScene()
{
    menuActor.SetDraw(ActorLayer::World,
                      [](const Actor&, Renderer& r)
                      {
                          bookMenu.Draw(r, width, height, mouseX, mouseY);
                      });
    menuActor.SetUpdate(
        [](Actor&, float dt)
        {
            if (screen == Screen::Main)
            {
                pendingBookAction = bookMenu.Update(dt);
            }
        });
    chapter1Actor.SetDraw(ActorLayer::World,
                          [](const Actor&, Renderer& r)
                          {
                              if (chapter1)
                              {
                                  chapter1->Draw(r, width, height);
                              }
                          });
    chapter1Actor.SetUpdate(
        [](Actor&, float dt)
        {
            if (screen == Screen::Playing && chapter1)
            {
                chapter1->Update(dt, keys);
            }
        });
    chapter2Actor.SetDraw(ActorLayer::World,
                          [](const Actor&, Renderer& r)
                          {
                              if (chapter2)
                              {
                                  chapter2->Draw(r, width, height);
                              }
                          });
    chapter2Actor.SetUpdate(
        [](Actor&, float dt)
        {
            if (screen == Screen::Playing && chapter2)
            {
                chapter2->Update(dt, keys);
            }
        });
    inventoryActor.SetDraw(
        ActorLayer::Overlay,
        [](const Actor&, Renderer& r)
        {
            DrawInventoryPanel(r, width, height, CurrentStatus(), mouseX, mouseY, inventoryView);
        });
    questActor.SetDraw(ActorLayer::Overlay,
                       [](const Actor&, Renderer& r)
                       {
                           wilderness->journal.Draw(r, width, height);
                       });
    pauseActor.SetDraw(
        ActorLayer::Overlay,
        [](const Actor&, Renderer&)
        {
            renderer->Rect(0,
                           0,
                           static_cast<float>(width),
                           static_cast<float>(height),
                           {0.01f, 0.025f, 0.02f, 0.72f});
            renderer->Rect(width * 0.5f - 220,
                           height * 0.5f - 115,
                           440,
                           (CanSkipChapter1() || CanSkipMaterials()) ? 315.0f : 245.0f,
                           {0.055f, 0.09f, 0.075f, 0.98f});
            renderer->Text(
                width * 0.5f - 40, height * 0.5f - 85, L"일시정지", {0.95f, 0.85f, 0.6f});
            renderer->Text(
                width * 0.5f - 126, height * 0.5f - 42, L"ESC를 다시 누르면 계속합니다.");
            DrawButton(MainButton(), L"메인화면으로");
            if (CanSkipChapter1() || CanSkipMaterials())
            {
                DrawButton(SkipButton(), CanSkipChapter1() ? L"챕터 1 스킵" : L"재료 수집 스킵");
            }
            renderer->Text(width * 0.5f - 163,
                           height * 0.5f + ((CanSkipChapter1() || CanSkipMaterials()) ? 162 : 92),
                           L"방문 기록과 현재 진행을 유지합니다.",
                           {0.65f, 0.73f, 0.65f});
        });
    wildernessActor.SetDraw(ActorLayer::World,
                            [](const Actor&, Renderer& r)
                            {
                                if (wilderness)
                                {
                                    wilderness->Draw(r, width, height);
                                }
                            });
    wildernessActor.SetUpdate(
        [](Actor&, float dt)
        {
            if (screen == Screen::Playing && !chapter1 && !chapter2 && wilderness)
            {
                wilderness->Update(dt, keys);
            }
        });
}

void Display()
{
    if (!renderer)
    {
        return;
    }
    const char* screenName = screen == Screen::Main      ? "main"
                             : screen == Screen::Playing ? "playing"
                             : screen == Screen::Paused  ? "paused"
                                                         : "inventory";
    Profiler::Get().BeginFrame(
        screenName, screen == Screen::Main ? 0 : Journey().activeRegion, width, height);
    renderer->BeginProfileFrame();
    menuActor.SetVisible(screen == Screen::Main);
    chapter1Actor.SetVisible(screen != Screen::Main && chapter1 && !chapter2);
    chapter2Actor.SetVisible(screen != Screen::Main && chapter2 != nullptr);
    wildernessActor.SetVisible(screen != Screen::Main && sessionStarted && !chapter1 && !chapter2);
    inventoryActor.SetVisible(screen == Screen::Inventory && sessionStarted);
    questActor.SetVisible(screen == Screen::Quest && sessionStarted);
    pauseActor.SetVisible(screen == Screen::Paused && sessionStarted);
    applicationScene.Draw(*renderer, ActorLayer::World);
    applicationScene.Draw(*renderer, ActorLayer::Overlay);
    renderer->Flush();
    renderer->EndProfileFrame();
    {
        ProfileScope present(ProfileMetric::FramePresent);
        glutSwapBuffers();
    }
    Profiler::Get().EndFrame();
}

void Resize(int w, int h)
{
    width = (std::max)(800, w);
    height = (std::max)(600, h);
    if (w < 800 || h < 600)
    {
        glutReshapeWindow(width, height);
    }
    if (renderer)
    {
        renderer->Resize(width, height);
    }
}

void KeyDown(unsigned char key, int, int)
{
    if (screen == Screen::Playing && !chapter1 && !chapter2 && wilderness &&
        wilderness->StoryStopped())
    {
        ResetInput();
        return;
    }
    key = Normalize(key);
    const bool field = !chapter1 && !chapter2 && wilderness && !wilderness->region;
    if (screen == Screen::Playing && field && SharedWorldMap().trailFinished && key != 27)
        return;
    if (keys[key])
    {
        return;
    }
    keys[key] = true;
    if (key == 'q' && field && (screen == Screen::Playing || screen == Screen::Quest))
    {
        if (screen == Screen::Playing && !wilderness->CanAct())
        {
            return;
        }
        screen = screen == Screen::Quest ? Screen::Playing : Screen::Quest;
        ResetInput();
        keys['q'] = true;
        return;
    }
    if (key == 'v' && screen == Screen::Playing && field && wilderness->CanAct())
    {
        wilderness->journal.guidance = !wilderness->journal.guidance;
        return;
    }
    if (key == 'e' && (screen == Screen::Playing || screen == Screen::Inventory))
    {
        if (screen == Screen::Playing && !chapter1 && !chapter2 && wilderness &&
            wilderness->DialogueActive())
        {
            return;
        }
        if (screen == Screen::Playing && chapter1)
        {
            if (!chapter1->CanOpenInventory())
            {
                return;
            }
            chapter1->OnInventoryOpened();
        }
        if (screen == Screen::Inventory &&
            (inventoryView.mapOpen || inventoryView.selectedItem >= 0))
        {
            inventoryView = {};
        }
        else
        {
            inventoryView = {};
            screen = screen == Screen::Inventory ? Screen::Playing : Screen::Inventory;
        }
        if (chapter1)
        {
            chapter1->StopSound();
        }
        ResetInput();
        keys['e'] = true;
        return;
    }
    if (key == 27)
    {
        if (screen == Screen::Inventory || screen == Screen::Quest)
        {
            // Inventory and its map remain open on ESC.
            return;
        }
        if (screen == Screen::Playing || screen == Screen::Paused)
        {
            screen = screen == Screen::Playing ? Screen::Paused : Screen::Playing;
            if (chapter1 && screen == Screen::Paused)
            {
                chapter1->StopSound();
            }
            ResetInput();
            keys[27] = true; // Holding ESC must not toggle repeatedly.
        }
        return;
    }
    if (screen == Screen::Playing && !chapter1 && !chapter2 && wilderness && key == 'f')
    {
        if (!wilderness->CanAct())
        {
            return;
        }
        if (wilderness->region == 0)
        {
            if (wilderness->Interact())
            {
                return;
            }
            int chapter = wilderness->NearbyRegion();
            if (chapter > 0)
            {
                EnterChapter(chapter);
            }
        }
        else if (Journey().CanLeave())
        {
            wilderness->ReturnToField(Journey().activeRegion);
            Journey().activeRegion = 0;
        }
    }
    if (screen == Screen::Playing && !chapter1 && !chapter2 && wilderness && key == 'g')
    {
        wilderness->Heal();
    }
    if (screen == Screen::Playing && chapter1 && key == 'f')
    {
        chapter1->Interact();
    }
    if (screen == Screen::Playing && chapter2)
    {
        if (key == 'f')
        {
            chapter2->Interact();
        }
        if (key == 'h')
        {
            chapter2->Heal();
        }
    }
}

void KeyUp(unsigned char key, int, int)
{
    keys[Normalize(key)] = false;
}

void Mouse(int button, int state, int x, int y)
{
    mouseX = x;
    mouseY = y;
    if (state == GLUT_UP && screen == Screen::Inventory && button == GLUT_LEFT_BUTTON)
    {
        ReleaseInventoryItem(width, height, x, y, CurrentStatus(), inventoryView);
        return;
    }
    if (state != GLUT_DOWN)
    {
        return;
    }
    if (screen == Screen::Quest && wilderness)
    {
        wilderness->journal.Mouse(width, height, x, y, button);
        return;
    }
    if (screen == Screen::Inventory)
    {
        if (button == GLUT_LEFT_BUTTON || button == GLUT_RIGHT_BUTTON)
        {
            ClickInventoryPanel(
                width, height, x, y, CurrentStatus(), inventoryView, button == GLUT_RIGHT_BUTTON);
        }
        return;
    }
    if (screen == Screen::Playing && !chapter1 && !chapter2 && wilderness)
    {
        if (button == GLUT_LEFT_BUTTON || button == GLUT_RIGHT_BUTTON)
        {
            wilderness->Click(button == GLUT_RIGHT_BUTTON, x, y);
        }
        return;
    }
    if (screen == Screen::Playing && chapter2)
    {
        if (button == GLUT_LEFT_BUTTON || button == GLUT_RIGHT_BUTTON)
        {
            chapter2->Click(button == GLUT_RIGHT_BUTTON, x, y);
        }
        return;
    }
    if (button != GLUT_LEFT_BUTTON)
    {
        return;
    }
    if (screen == Screen::Main)
    {
        BookMenu::Action action = bookMenu.Click(x, y, width, height);
        if (action >= BookMenu::Action::Chapter1 && action <= BookMenu::Action::Chapter8)
        {
            EnterChapter(static_cast<int>(action) - static_cast<int>(BookMenu::Action::Chapter1) +
                             1,
                         sessionStarted);
        }
        else if (action == BookMenu::Action::DebugWilderness && DebugChapterBookmarks)
        {
            if (!wilderness)
            {
                wilderness.reset(new Wilderness());
            }
            sessionStarted = true;
            // Debug travel does not complete a chapter or award its map fragment.
            // Keep the existing field position, exploration and combat state.
            if (chapter1)
            {
                chapter1->StopSound();
            }
            chapter1.reset();
            chapter2.reset();
            wilderness->region = 0;
            Journey().activeRegion = 0;
            inventoryView = {};
            screen = Screen::Playing;
            ResetInput();
        }
        else if (action == BookMenu::Action::Resume && sessionStarted)
        {
            screen = Screen::Playing;
            ResetInput();
        }
        else if (action == BookMenu::Action::Exit)
        {
            Close();
            glutLeaveMainLoop();
        }
        return; // Starting the game cannot also advance its first monologue page.
    }
    if (screen == Screen::Paused)
    {
        if (CanSkipMaterials() && SkipButton().Contains(x, y))
        {
            wilderness->SkipMaterials();
            screen = Screen::Playing;
            ResetInput();
            return;
        }
        if (CanSkipChapter1() && SkipButton().Contains(x, y))
        {
            FinishChapter1();
            return;
        }
        if (MainButton().Contains(x, y))
        {
            screen = Screen::Main;
            bookMenu.OpenChapters();
            ResetInput();
        }
        return;
    }
    if (chapter1 && chapter1->DialogueActive())
    {
        chapter1->AdvanceDialogue();
        ResetInput();
    }
}

void MouseWheel(int, int direction, int x, int y)
{
    if (screen == Screen::Quest && wilderness)
    {
        wilderness->journal.Mouse(width, height, x, y, direction > 0 ? 3 : 4);
        glutPostRedisplay();
    }
}

void MouseMove(int x, int y)
{
    mouseX = x;
    mouseY = y;
    glutPostRedisplay();
}

std::string MonitoringUtf8(const std::wstring& value)
{
    if (value.empty())
    {
        return {};
    }
    int size = WideCharToMultiByte(
        CP_UTF8, 0, value.data(), int(value.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0)
    {
        return {};
    }
    std::string result(size, '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, value.data(), int(value.size()), &result[0], size, nullptr, nullptr);
    return result;
}

void PublishMonitoring()
{
    static auto next = std::chrono::steady_clock::time_point{};
    static std::uint64_t sequence = 0;
    auto now = std::chrono::steady_clock::now();
    if (now < next)
    {
        return;
    }
    next = now + std::chrono::milliseconds(250);
    std::vector<MonitoringStage> stages(2);
    stages[0].id = 0;
    stages[0].name = "야생 지대 · 서쪽";
    stages[1].id = 1;
    stages[1].name = "모험의 시작";
    if (chapter1)
    {
        stages[1] = chapter1->Monitoring();
    }
    if (wilderness)
    {
        stages[0] = wilderness->MonitoringField();
    }
    stages[0].status = SharedWorldMap().trailFinished ? "방문 완료"
                       : wilderness && Journey().activeRegion == 0 ? "방문 중"
                       : SharedWorldMap().trailQuest ? "방문 완료" : "미방문";
    stages[1].status = Journey().Completed(1) ? "방문 완료"
                       : Journey().Visited(1) ? "방문 중"
                                              : "미방문";
    const char* state = screen == Screen::Playing  ? "게임"
                        : screen == Screen::Main   ? "메인화면"
                        : screen == Screen::Paused ? "일시정지"
                                                   : screen == Screen::Quest   ? "퀘스트"
                                                   : "인벤토리";
    int monitoringRegion = sessionStarted ? Journey().activeRegion : -1;
    if (wilderness)
    {
        const auto villages = wilderness->MonitoringVillages();
        stages.insert(stages.end(), villages.begin(), villages.end());
        if (sessionStarted && Journey().activeRegion == 0 && wilderness->CurrentVillage() >= 0)
        {
            monitoringRegion = 9 + wilderness->CurrentVillage();
        }
    }
    bool running =
        screen == Screen::Playing && (!gameWindow || GetForegroundWindow() == gameWindow);
    auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
    MonitoringPlayer player;
    MonitoringProgress progress;
    progress.started = sessionStarted;
    progress.objective = !sessionStarted               ? "게임 시작 전"
                         : chapter1                    ? chapter1->MonitoringQuest()
                         : Journey().activeRegion == 0 ? "야생 지대 탐험"
                                                       : "지역 스토리 미구현";
    const auto& map = SharedWorldMap();
    auto addQuest = [&](const wchar_t* title, bool accepted, bool done)
    {
        auto& list = done       ? progress.completedQuests
                     : accepted ? progress.activeQuests
                                : progress.availableQuests;
        list.push_back(MonitoringUtf8(title));
    };
    addQuest(L"지도의 길을 따라가기", map.trailQuest, map.trailFinished || (map.bridgeQuest && !map.bridgeRepaired));
    addQuest(L"다리 수리하기", map.bridgeQuest, map.bridgeRepaired);
    QuestJournal journal;
    for (int id : {1, 2})
        addQuest(journal.Title(id), journal.Accepted(id), journal.Done(id));
    progress.visited = Journey().visited;
    progress.completed = Journey().completed;
    progress.mapPieces = Journey().mapPieces;
    progress.ending = Journey().ending == JourneyEnding::Happy ? "해피엔딩"
                      : Journey().ending == JourneyEnding::Bad ? "배드엔딩"
                                                               : "미정";
    if (sessionStarted && (chapter1 || chapter2 || wilderness))
    {
        const auto status = CurrentStatus();
        player.available = true;
        player.level = status.level;
        player.experience = status.experience;
        player.nextLevelExperience = status.level < RpgProgression::MaxLevel
                                         ? RpgProgression::Threshold(status.level + 1)
                                         : 0;
        player.hp = status.hp;
        player.maxHp = status.maxHp;
        player.attack = status.attack;
        player.defense = status.defense;
        player.skills.assign(status.skillsUnlocked.begin(),
                             status.skillsUnlocked.begin() + status.skillCount);
        player.items = status.items;
        player.effects = MonitoringUtf8(status.effects);
        player.sampleEffect = status.showSampleEffect;
        progress.mapPieces |= status.mapPieces;
    }
    monitoringServer.Publish(MonitoringJson(
        stages, ++sequence, timestamp, state, monitoringRegion, running, player, progress));
}

void Tick(int)
{
    ProfileScope profileScope(ProfileMetric::AppUpdate);
    if (!renderer)
    {
        return;
    }
    auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - previous).count();
    previous = now;
    if (!gameWindow || GetForegroundWindow() == gameWindow)
    {
        keys[16] = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        applicationScene.Update(dt);
        // Enter only after traversal; constructing the chapter mutates its scene graph.
        if (pendingBookAction == BookMenu::Action::Chapter1)
        {
            pendingBookAction = BookMenu::Action::None;
            EnterChapter(1, false);
        }
        if (screen == Screen::Playing && chapter1 && chapter1->ReadyForChapter2())
        {
            FinishChapter1();
        }
    }
    else
    {
        std::fill(std::begin(keys), std::end(keys), false);
        if (chapter1)
        {
            chapter1->StopSound();
        }
    }
    if (screen == Screen::Playing && (chapter1 || chapter2 || wilderness))
        (void)CurrentStatus(); // Record acquisition order even when the inventory is closed.
    PublishMonitoring();
    glutPostRedisplay();
    glutTimerFunc(16, Tick, 0);
}
} // namespace

int main(int argc, char** argv)
{
    ConfigureApplicationScene();
    (void)SharedWorldMap();
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_CORE_PROFILE);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(width, height);
    glutCreateWindow("Fox And Rose");
    gameWindow = GetActiveWindow();
    if (gameWindow)
    {
        SetWindowTextW(gameWindow, L"Fox And Rose");
    }
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glewExperimental = GL_TRUE;
    GLenum status = glewInit();
    if (status != GLEW_OK || !GLEW_VERSION_3_3)
    {
        MessageBoxW(nullptr,
                    L"OpenGL 3.3 초기화에 실패했습니다. 그래픽 드라이버를 확인하세요.",
                    L"렌더러 초기화 실패",
                    MB_OK | MB_ICONERROR);
        glutDestroyWindow(glutGetWindow());
        return 1;
    }
    // GLEW may leave GL_INVALID_ENUM after querying a core context.
    while (glGetError() != GL_NO_ERROR)
    {
    }
    renderer.reset(new Renderer(width, height));
    if (!renderer->IsInitialized())
    {
        MessageBoxW(
            nullptr,
            L"셰이더를 초기화하지 못했습니다. 실행 파일 옆 Shaders 폴더와 콘솔 로그를 확인하세요.",
            L"렌더러 초기화 실패",
            MB_OK | MB_ICONERROR);
        renderer.reset();
        glutDestroyWindow(glutGetWindow());
        return 1;
    }
    screen = Screen::Main;
    PublishMonitoring();
    monitoringServer.Start();
    glutDisplayFunc(Display);
    glutReshapeFunc(Resize);
    glutKeyboardFunc(KeyDown);
    glutKeyboardUpFunc(KeyUp);
    glutMouseFunc(Mouse);
    glutMouseWheelFunc(MouseWheel);
    glutPassiveMotionFunc(MouseMove);
    glutMotionFunc(MouseMove);
    glutCloseFunc(Close);
    glutIgnoreKeyRepeat(1);
    previous = std::chrono::steady_clock::now();
    glutTimerFunc(16, Tick, 0);
    glutMainLoop();
    Profiler::Get().Shutdown();
    monitoringServer.Stop();
    return 0;
}
