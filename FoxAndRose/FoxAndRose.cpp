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
#include <windows.h>
#include <timeapi.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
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
GLFWwindow* gameWindow = nullptr;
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
    return {width * 0.5f - 155, height * 0.5f - 48, 310, 84};
}

Button ExitButton()
{
    return {width * 0.5f - 155, height * 0.5f + 72, 310, 84};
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

void EnterChapter(int chapter)
{
    if (sessionStarted && !Journey().CanLeave() && Journey().activeRegion != chapter)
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
    Journey().mapPieces |= chapter1->Status().mapPieces | 1;
    Journey().axeEquipped = true;
    Journey().axeOwned = true;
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
    pauseActor.SetDraw(ActorLayer::Overlay, [](const Actor&, Renderer& r)
    {
        const float x = width * 0.5f, y = height * 0.5f;
        const Color gold{0.95f, 0.85f, 0.6f};
        r.Rect(0, 0, float(width), float(height), {0.01f, 0.025f, 0.02f, 0.72f});
        r.Rect(x - 202, y - 224, 404, 448, gold);
        r.Rect(x - 200, y - 222, 400, 444, {0.055f, 0.09f, 0.075f});
        const Vec2 a{x - 114, y - 174}, b{x - 91, y - 158}, c{x - 114, y - 142};
        r.Line(a, b, 3, gold);
        r.Line(b, c, 3, gold);
        r.Line(c, a, 3, gold);
        r.Text(x + 20, y - 158, L"일시정지 중", gold, 1.55f, true, true);
        r.Text(x, y - 103, L"ESC를 눌러 계속하기", Color(), 0.9f, true, true);
        DrawButton(MainButton(), L"메인화면으로 이동하기");
        DrawButton(ExitButton(), L"게임 종료하기");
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
        glfwSwapBuffers(gameWindow);
    }
    Profiler::Get().EndFrame();
}

void Resize(int w, int h)
{
    if (w <= 0 || h <= 0)
        return;
    width = w;
    height = h;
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
    if (state == GLFW_RELEASE && screen == Screen::Inventory && button == GLFW_MOUSE_BUTTON_LEFT)
    {
        ReleaseInventoryItem(width, height, x, y, CurrentStatus(), inventoryView);
        return;
    }
    if (state != GLFW_PRESS)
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
        if (button == GLFW_MOUSE_BUTTON_LEFT || button == GLFW_MOUSE_BUTTON_RIGHT)
        {
            ClickInventoryPanel(
                width, height, x, y, CurrentStatus(), inventoryView, button == GLFW_MOUSE_BUTTON_RIGHT);
        }
        return;
    }
    if (screen == Screen::Playing && !chapter1 && !chapter2 && wilderness)
    {
        if (button == GLFW_MOUSE_BUTTON_LEFT || button == GLFW_MOUSE_BUTTON_RIGHT)
        {
            wilderness->Click(button == GLFW_MOUSE_BUTTON_RIGHT, x, y);
        }
        return;
    }
    if (screen == Screen::Playing && chapter2)
    {
        if (button == GLFW_MOUSE_BUTTON_LEFT || button == GLFW_MOUSE_BUTTON_RIGHT)
        {
            chapter2->Click(button == GLFW_MOUSE_BUTTON_RIGHT, x, y);
        }
        return;
    }
    if (button != GLFW_MOUSE_BUTTON_LEFT)
    {
        return;
    }
    if (screen == Screen::Main)
    {
        BookMenu::Action action = bookMenu.Click(x, y, width, height);
        if (action == BookMenu::Action::Resume && sessionStarted)
        {
            screen = Screen::Playing;
            ResetInput();
        }
        else if (action == BookMenu::Action::Exit)
        {
            glfwSetWindowShouldClose(gameWindow, GLFW_TRUE);
        }
        return; // Starting the game cannot also advance its first monologue page.
    }
    if (screen == Screen::Paused)
    {
        if (ExitButton().Contains(x, y))
        {
            glfwSetWindowShouldClose(gameWindow, GLFW_TRUE);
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
    }
}

void MouseMove(int x, int y)
{
    mouseX = x;
    mouseY = y;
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
        screen == Screen::Playing && glfwGetWindowAttrib(gameWindow, GLFW_FOCUSED);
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

void Tick()
{
    ProfileScope profileScope(ProfileMetric::AppUpdate);
    if (!renderer)
    {
        return;
    }
    auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - previous).count();
    previous = now;
    if (glfwGetWindowAttrib(gameWindow, GLFW_FOCUSED))
    {
        keys[16] = glfwGetKey(gameWindow, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                   glfwGetKey(gameWindow, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
        applicationScene.Update(dt);
        // Enter only after traversal; constructing the chapter mutates its scene graph.
        if (pendingBookAction == BookMenu::Action::Chapter1)
        {
            pendingBookAction = BookMenu::Action::None;
            EnterChapter(1);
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
}

// Mouse coordinates use window units, while rendering and UI hit tests use framebuffer pixels.
void Cursor(GLFWwindow* window, double x, double y)
{
    int w, h;
    glfwGetWindowSize(window, &w, &h);
    if (w > 0 && h > 0)
        MouseMove(int(x * width / w), int(y * height / h));
}

void RefreshCursor(GLFWwindow* window)
{
    double x, y;
    glfwGetCursorPos(window, &x, &y);
    Cursor(window, x, y);
}

void Keyboard(GLFWwindow*, int key, int, int action, int)
{
    if (action == GLFW_REPEAT)
        return;
    // Physical keys keep WASD and shortcuts independent of the current IME.
    if (key == GLFW_KEY_ESCAPE)
        key = 27;
    else if (key < GLFW_KEY_SPACE || key > GLFW_KEY_GRAVE_ACCENT)
        return;
    if (action == GLFW_PRESS)
        KeyDown(static_cast<unsigned char>(key), 0, 0);
    else
        KeyUp(static_cast<unsigned char>(key), 0, 0);
}

void BindInput(GLFWwindow* window)
{
    glfwSetWindowSizeLimits(window, 800, 600, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwSetFramebufferSizeCallback(window, [](GLFWwindow* w, int x, int y) {
        Resize(x, y);
        RefreshCursor(w);
    });
    glfwSetWindowFocusCallback(window, [](GLFWwindow*, int focused) {
        ResetInput();
        if (!focused)
            inventoryView.dragItem = inventoryView.dragSource = -1;
    });
    glfwSetKeyCallback(window, Keyboard);
    glfwSetCursorPosCallback(window, Cursor);
    glfwSetMouseButtonCallback(window, [](GLFWwindow* w, int button, int action, int) {
        if (button != GLFW_MOUSE_BUTTON_LEFT && button != GLFW_MOUSE_BUTTON_RIGHT)
            return;
        RefreshCursor(w);
        Mouse(button, action, mouseX, mouseY);
    });
    glfwSetScrollCallback(window, [](GLFWwindow* w, double, double dy) {
        if (dy == 0)
            return;
        RefreshCursor(w);
        MouseWheel(0, dy > 0 ? 1 : -1, mouseX, mouseY);
    });
    RefreshCursor(window);
}

bool InitializeGraphics()
{
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_DEPTH_BITS, 0);
    glfwWindowHint(GLFW_STENCIL_BITS, 0);
    gameWindow = glfwCreateWindow(width, height, "Fox And Rose", nullptr, nullptr);
    if (!gameWindow)
        return false;
    glfwMakeContextCurrent(gameWindow);
    // The event loop already paces frames. A second wait here can miss a refresh.
    glfwSwapInterval(0);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK || !GLEW_VERSION_3_3)
        return false;
    // GLEW can query unsupported extensions when creating a core context.
    while (glGetError() != GL_NO_ERROR) {}
    glfwGetFramebufferSize(gameWindow, &width, &height);
    renderer.reset(new Renderer(width, height));
    return renderer->IsInitialized();
}
} // namespace

int main()
{
    ConfigureApplicationScene();
    (void)SharedWorldMap();
    glfwSetErrorCallback([](int code, const char* message) {
        std::cerr << "GLFW " << code << ": " << message << '\n';
    });
    const bool ready = glfwInit() && InitializeGraphics();
    if (ready)
    {
        screen = Screen::Main;
        BindInput(gameWindow);
        PublishMonitoring();
        monitoringServer.Start();
        const bool fineTimer = timeBeginPeriod(1) == TIMERR_NOERROR;
        ResetInput();
        while (!glfwWindowShouldClose(gameWindow))
        {
            const double start = glfwGetTime();
            glfwPollEvents();
            if (glfwWindowShouldClose(gameWindow))
                break;
            Tick();
            if (glfwGetWindowAttrib(gameWindow, GLFW_ICONIFIED))
            {
                glfwWaitEventsTimeout(0.1);
                continue;
            }
            Display();
            // GLFW's Win32 wait uses whole milliseconds. Round up to avoid a busy loop.
            while (!glfwWindowShouldClose(gameWindow))
            {
                const double remaining = 0.016 - (glfwGetTime() - start);
                if (remaining <= 0)
                    break;
                glfwWaitEventsTimeout(std::ceil(remaining * 1000.0) / 1000.0);
            }
        }
        if (fineTimer)
            timeEndPeriod(1);
    }
    else
    {
        MessageBoxW(nullptr, L"그래픽 초기화에 실패했습니다. OpenGL 3.3 드라이버와 셰이더 파일, "
                             L"콘솔 로그를 확인하세요.", L"렌더러 초기화 실패", MB_OK | MB_ICONERROR);
    }
    // Destroy GL resources while the context is still current.
    Close();
    Profiler::Get().Shutdown();
    if (gameWindow)
        glfwDestroyWindow(gameWindow);
    glfwTerminate();
    return ready ? 0 : 1;
}
