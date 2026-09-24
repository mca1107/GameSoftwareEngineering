#pragma once
#include "Actor.h"

// Scene graph owns every node. Camera and game rules are not renderable Actors.
class SceneGraph
{
public:
    SceneGraph() : m_Root("Scene")
    {
    }

    SceneGraph(const SceneGraph&) = delete;
    SceneGraph& operator=(const SceneGraph&) = delete;

    Actor& Root()
    {
        return m_Root;
    }

    Actor* Find(const std::string& name)
    {
        return m_Root.Find(name);
    }

    void Update(float dt)
    {
        ProfileScope profileScope(ProfileMetric::SceneUpdate);
        m_Root.Update(dt);
    }

    std::vector<Actor*> Collect(ActorLayer layer)
    {
        ProfileScope profileScope(ProfileMetric::SceneCollect);
        std::vector<Actor*> actors;
        m_Root.Collect(layer, actors);
        Profiler::Get().Count(ProfileCounter::SceneCollectedActors, actors.size());
        return actors;
    }

    void Draw(Renderer& renderer, ActorLayer layer)
    {
        auto actors = Collect(layer);
        for (const Actor* actor : actors)
        {
            actor->Draw(renderer);
        }
    }

private:
    Actor m_Root;
};
