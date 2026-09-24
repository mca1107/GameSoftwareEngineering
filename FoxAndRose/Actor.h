#pragma once
#include "Renderer.h"
#include "Profiler.h"
#include <algorithm>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

enum class ActorLayer
{
    Ground,
    Shadows,
    GroundEffects,
    World,
    Effects,
    Hud,
    Overlay
};

// An Actor is a logical object, not an individual triangle in its model.
// Children inherit translation, visibility and activation from their parent.
class Actor
{
public:
    using DrawFunction = std::function<void(const Actor&, Renderer&)>;
    using UpdateFunction = std::function<void(Actor&, float)>;

    explicit Actor(std::string name = {}, Vec2 localPosition = {})
        : m_Position(localPosition), m_Name(std::move(name))
    {
    }

    virtual ~Actor() = default;

    // Derived models expose geometry; Renderer decides visibility and draw order.
    virtual RenderFootprint Footprint() const
    {
        return {};
    }

    Actor(const Actor&) = delete;
    Actor& operator=(const Actor&) = delete;
    Actor& operator=(Actor&&) = delete;

    // Only unattached construction values can move; graph nodes have stable addresses.
    Actor(Actor&& other)
        : m_Position(other.m_Position), m_Name(TakeDetachedName(other)), m_Visible(other.m_Visible),
          m_Active(other.m_Active), m_Layer(other.m_Layer), m_Draw(std::move(other.m_Draw)),
          m_Shadow(std::move(other.m_Shadow)), m_Update(std::move(other.m_Update))
    {
    }

    Vec2& LocalPosition()
    {
        return m_Position;
    }

    const Vec2& LocalPosition() const
    {
        return m_Position;
    }

    Vec2 WorldPosition() const
    {
        const Vec2 parent = m_Parent ? m_Parent->WorldPosition() : Vec2{};
        return {parent.x + m_Position.x, parent.y + m_Position.y};
    }

    void SetWorldPosition(Vec2 world)
    {
        const Vec2 parent = m_Parent ? m_Parent->WorldPosition() : Vec2{};
        m_Position = {world.x - parent.x, world.y - parent.y};
    }

    const std::string& Name() const
    {
        return m_Name;
    }

    Actor* Parent() const
    {
        return m_Parent;
    }

    void SetVisible(bool visible)
    {
        m_Visible = visible;
    }

    void SetActive(bool active)
    {
        m_Active = active;
    }

    bool IsActive() const
    {
        return m_Active && (!m_Parent || m_Parent->IsActive());
    }

    bool IsVisible() const
    {
        return m_Visible && IsActive() && (!m_Parent || m_Parent->IsVisible());
    }

    void SetDraw(ActorLayer layer, DrawFunction draw)
    {
        m_Layer = layer;
        m_Draw = std::move(draw);
    }

    void SetShadow(DrawFunction shadow)
    {
        m_Shadow = std::move(shadow);
    }

    void DrawShadow(Renderer& renderer) const
    {
        TraversalScope traversal(*this);
        if (IsVisible() && m_Shadow)
        {
            m_Shadow(*this, renderer);
        }
    }

    void SetUpdate(UpdateFunction update)
    {
        m_Update = std::move(update);
    }

    template <class T = Actor, class... Args> T& CreateChild(Args&&... args)
    {
        RequireStructuralChange();
        std::unique_ptr<T> child(new T(std::forward<Args>(args)...));
        T& result = *child;
        Adopt(std::move(child));
        return result;
    }

    void Draw(Renderer& renderer) const
    {
        TraversalScope traversal(*this);
        if (IsVisible() && m_Draw)
        {
            Profiler::Get().Count(ProfileCounter::ActorDrawCalls);
            m_Draw(*this, renderer);
        }
    }

    void Update(float dt)
    {
        Profiler::Get().Count(ProfileCounter::ActorUpdateVisits);
        TraversalScope traversal(*this);
        if (!IsActive())
        {
            return;
        }
        if (m_Update)
        {
            m_Update(*this, dt);
        }
        for (const auto& child : m_Children)
        {
            child->Update(dt);
        }
    }

    void Collect(ActorLayer layer, std::vector<Actor*>& result)
    {
        Profiler::Get().Count(ProfileCounter::ActorCollectVisits);
        if (!IsVisible())
        {
            return;
        }
        if (m_Layer == layer && m_Draw)
        {
            result.push_back(this);
        }
        for (const auto& child : m_Children)
        {
            child->Collect(layer, result);
        }
    }

    Actor* Find(const std::string& name)
    {
        if (m_Name == name)
        {
            return this;
        }
        for (const auto& child : m_Children)
        {
            if (Actor* found = child->Find(name))
            {
                return found;
            }
        }
        return nullptr;
    }

    // Call structural operations outside Update/Draw traversal.
    bool Reparent(Actor& newParent)
    {
        RequireStructuralChange();
        newParent.RequireStructuralChange();
        if (m_Parent == &newParent)
        {
            return true;
        }
        if (!m_Parent || !newParent.Accepts(*this))
        {
            return false;
        }
        for (Actor* ancestor = &newParent; ancestor; ancestor = ancestor->m_Parent)
        {
            if (ancestor == this)
            {
                return false;
            }
        }
        auto& siblings = m_Parent->m_Children;
        auto found = std::find_if(siblings.begin(),
                                  siblings.end(),
                                  [this](const std::unique_ptr<Actor>& child)
                                  {
                                      return child.get() == this;
                                  });
        if (found == siblings.end())
        {
            return false;
        }
        const Vec2 world = WorldPosition();
        const Vec2 parentWorld = newParent.WorldPosition();
        newParent.m_Children.reserve(newParent.m_Children.size() + 1);
        std::unique_ptr<Actor> owned = std::move(*found);
        siblings.erase(found);
        m_Position = {world.x - parentWorld.x, world.y - parentWorld.y};
        newParent.Adopt(std::move(owned));
        return true;
    }

    bool RemoveChild(Actor& actor)
    {
        RequireStructuralChange();
        auto found = std::find_if(m_Children.begin(),
                                  m_Children.end(),
                                  [&actor](const std::unique_ptr<Actor>& child)
                                  {
                                      return child.get() == &actor;
                                  });
        if (found == m_Children.end())
        {
            return false;
        }
        m_Children.erase(found);
        return true;
    }

protected:
    void RequireStructuralChange() const
    {
        if (GraphRoot().m_TraversalDepth != 0)
        {
            throw std::logic_error("Change scene topology outside Update/Draw traversal");
        }
    }

    std::vector<std::unique_ptr<Actor>> m_Children;

    virtual bool Accepts(const Actor&) const
    {
        return true;
    }

    void Adopt(std::unique_ptr<Actor> child)
    {
        RequireStructuralChange();
        if (!Accepts(*child))
        {
            throw std::invalid_argument("Actor group type mismatch");
        }
        child->m_Parent = this;
        m_Children.push_back(std::move(child));
    }

private:
    const Actor& GraphRoot() const
    {
        return m_Parent ? m_Parent->GraphRoot() : *this;
    }

    class TraversalScope
    {
    public:
        explicit TraversalScope(const Actor& actor) : m_Root(actor.GraphRoot())
        {
            ++m_Root.m_TraversalDepth;
        }

        ~TraversalScope()
        {
            --m_Root.m_TraversalDepth;
        }

    private:
        const Actor& m_Root;
    };

    static std::string TakeDetachedName(Actor& actor)
    {
        if (actor.m_Parent || !actor.m_Children.empty())
        {
            throw std::logic_error("Attached Actors cannot move");
        }
        return std::move(actor.m_Name);
    }

    Vec2 m_Position;
    mutable unsigned m_TraversalDepth = 0;
    Actor* m_Parent = nullptr;
    std::string m_Name;
    bool m_Visible = true;
    bool m_Active = true;
    ActorLayer m_Layer = ActorLayer::World;
    DrawFunction m_Draw;
    DrawFunction m_Shadow;
    UpdateFunction m_Update;
};

// Typed views keep the existing gameplay loops readable while the graph owns objects.
// Erasing nodes never moves another Actor or invalidates references to surviving nodes.
template <class T> class ActorGroup : public Actor
{
public:
    explicit ActorGroup(std::string name) : Actor(std::move(name))
    {
    }

    template <class Iterator, class Reference> class IndirectIterator
    {
    public:
        explicit IndirectIterator(Iterator iterator) : m_Iterator(iterator)
        {
        }

        Reference operator*() const
        {
            return static_cast<Reference>(**m_Iterator);
        }

        IndirectIterator& operator++()
        {
            ++m_Iterator;
            return *this;
        }

        bool operator!=(const IndirectIterator& other) const
        {
            return m_Iterator != other.m_Iterator;
        }

    private:
        Iterator m_Iterator;
    };

    auto begin()
    {
        return IndirectIterator<decltype(m_Children.begin()), T&>(m_Children.begin());
    }

    auto end()
    {
        return IndirectIterator<decltype(m_Children.end()), T&>(m_Children.end());
    }

    auto begin() const
    {
        return IndirectIterator<decltype(m_Children.begin()), const T&>(m_Children.begin());
    }

    auto end() const
    {
        return IndirectIterator<decltype(m_Children.end()), const T&>(m_Children.end());
    }

    size_t size() const
    {
        return m_Children.size();
    }

    T& operator[](size_t index)
    {
        return static_cast<T&>(*m_Children.at(index));
    }

    const T& operator[](size_t index) const
    {
        return static_cast<const T&>(*m_Children.at(index));
    }

    void SetInitializer(std::function<void(T&)> initialize)
    {
        m_Initialize = std::move(initialize);
        for (T& actor : *this)
        {
            m_Initialize(actor);
        }
    }

    void push_back(T&& value)
    {
        T& actor = CreateChild<T>(std::move(value));
        if (m_Initialize)
        {
            m_Initialize(actor);
        }
    }

    void clear()
    {
        RequireStructuralChange();
        m_Children.clear();
    }

    template <class Predicate> void RemoveIf(Predicate predicate)
    {
        RequireStructuralChange();
        m_Children.erase(std::remove_if(m_Children.begin(),
                                        m_Children.end(),
                                        [&](const std::unique_ptr<Actor>& actor)
                                        {
                                            return predicate(static_cast<const T&>(*actor));
                                        }),
                         m_Children.end());
    }

protected:
    bool Accepts(const Actor& actor) const override
    {
        return dynamic_cast<const T*>(&actor) != nullptr;
    }

private:
    std::function<void(T&)> m_Initialize;
};
