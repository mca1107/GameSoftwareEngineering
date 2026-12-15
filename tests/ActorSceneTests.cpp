#include "../FoxAndRose/SceneGraph.h"
#include <cassert>
#include <cmath>

namespace
{
struct TestActor : Actor
{
    explicit TestActor(int value) : Actor("Test"), value(value)
    {
    }

    int value;
};

bool Near(Vec2 a, Vec2 b)
{
    return std::abs(a.x - b.x) < 0.0001f && std::abs(a.y - b.y) < 0.0001f;
}

void HierarchyAndVisibility()
{
    SceneGraph scene;
    Actor& parent = scene.Root().CreateChild<Actor>("Parent", Vec2{10, 20});
    Actor& child = parent.CreateChild<Actor>("Child", Vec2{2, 3});
    child.SetDraw(ActorLayer::World,
                  [](const Actor&, Renderer&)
                  {
                  });
    assert(Near(child.WorldPosition(), {12, 23}));
    assert(scene.Collect(ActorLayer::World).size() == 1);
    parent.SetVisible(false);
    assert(scene.Collect(ActorLayer::World).empty());
    parent.SetVisible(true);
    parent.LocalPosition() = {30, 40};
    assert(Near(child.WorldPosition(), {32, 43}));
    child.SetWorldPosition({35, 46});
    assert(Near(child.LocalPosition(), {5, 6}));

    int ticks = 0;
    child.SetUpdate(
        [&ticks](Actor&, float)
        {
            ++ticks;
        });
    parent.SetActive(false);
    scene.Update(0.1f);
    assert(ticks == 0);
    parent.SetActive(true);
    scene.Update(0.1f);
    assert(ticks == 1);
}

void ReparentAndOwnership()
{
    SceneGraph scene;
    Actor& left = scene.Root().CreateChild<Actor>("Left", Vec2{10, 0});
    Actor& right = scene.Root().CreateChild<Actor>("Right", Vec2{-5, 0});
    Actor& child = left.CreateChild<Actor>("Child", Vec2{2, 0});
    assert(!left.Reparent(child)); // Cycles must not be admitted.
    assert(child.Reparent(right));
    assert(child.Parent() == &right);
    assert(Near(child.WorldPosition(), {12, 0}));
    assert(Near(child.LocalPosition(), {17, 0}));
    assert(right.Reparent(scene.Root())); // Same parent is a no-op.
    assert(right.RemoveChild(child));
    assert(scene.Find("Child") == nullptr);
}

void StableTypedNodes()
{
    SceneGraph scene;
    auto& group = scene.Root().CreateChild<ActorGroup<TestActor>>("Typed");
    group.SetInitializer(
        [](TestActor& actor)
        {
            actor.SetDraw(ActorLayer::World,
                          [](const Actor&, Renderer&)
                          {
                          });
        });
    group.push_back(TestActor(0));
    TestActor* first = &group[0];
    for (int i = 1; i < 1000; ++i)
    {
        group.push_back(TestActor(i));
    }
    assert(&group[0] == first);
    group.RemoveIf(
        [](const TestActor& actor)
        {
            return actor.value % 2 == 1;
        });
    assert(group.size() == 500);
    assert(&group[0] == first);
    assert(scene.Collect(ActorLayer::World).size() == 500);
    const auto& constGroup = group;
    for (const TestActor& actor : constGroup)
    {
        assert(actor.value % 2 == 0);
    }
    Actor& wrongType = scene.Root().CreateChild<Actor>("WrongType");
    assert(!wrongType.Reparent(group));
    group.clear();
    assert(scene.Collect(ActorLayer::World).empty());
}

void RejectMutationDuringTraversal()
{
    SceneGraph scene;
    Actor& child = scene.Root().CreateChild<Actor>("Child");
    bool rejected = false;
    child.SetUpdate(
        [&](Actor&, float)
        {
            try
            {
                scene.Root().RemoveChild(child);
            }
            catch (const std::logic_error&)
            {
                rejected = true;
            }
        });
    scene.Update(0.1f);
    assert(rejected);
    assert(scene.Find("Child") == &child);
    // The traversal lock must be released afterward.
    assert(scene.Root().RemoveChild(child));
}
}

int main()
{
    HierarchyAndVisibility();
    ReparentAndOwnership();
    StableTypedNodes();
    RejectMutationDuringTraversal();
}
