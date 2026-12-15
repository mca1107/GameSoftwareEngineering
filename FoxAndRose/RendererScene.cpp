#include "stdafx.h"
#include "Renderer.h"
#include "SceneGraph.h"
#include "Profiler.h"
#include <algorithm>
#include <numeric>
#include <queue>
#include <functional>

Vec2 Renderer::ProjectWorld(const RenderView& view, Vec2 position, float height)
{
    float x = (position.x - view.camera.x) * view.groundScale;
    float y = (position.y - view.camera.y) * view.groundScale;
    return {view.width * 0.5f + (x - y) * view.scale,
            view.height * 0.53f + (x + y) * view.scale * 0.5f - height * view.scale};
}

void Renderer::DrawScene(SceneGraph& scene,
                         const RenderView& view,
                         float time,
                         SceneOrdering ordering)
{
    ProfileScope rendering(ProfileMetric::RendererScene);
    Renderer& r = *this;
    const int width = view.width, height = view.height;
    const float scale = view.scale / 28;
    auto Project = [&](float x, float y, float z = 0)
    {
        return ProjectWorld(view, {x, y}, z);
    };
    Begin(time);
    if (ordering == SceneOrdering::Depth)
    {
        scene.Draw(r, ActorLayer::Ground);
        scene.Draw(r, ActorLayer::Shadows);
        auto objects = scene.Collect(ActorLayer::World);
        const size_t candidates = objects.size();
        Profiler::Get().Count(ProfileCounter::WorldCandidates, candidates);
        objects.erase(std::remove_if(objects.begin(),
                                     objects.end(),
                                     [&](const Actor* actor)
                                     {
                                         Vec2 p = ProjectWorld(view, actor->WorldPosition());
                                         float margin = (std::max)(120.0f, 110 * scale);
                                         return p.x < -margin || p.x > width + margin ||
                                                p.y < -margin || p.y > height + margin;
                                     }),
                      objects.end());
        Profiler::Get().Count(ProfileCounter::WorldVisibleActors, objects.size());
        Profiler::Get().Count(ProfileCounter::WorldCulledActors, candidates - objects.size());
        if (r.BeginShadows())
        {
            for (const Actor* actor : objects)
            {
                actor->DrawShadow(r);
            }
            r.EndShadows();
        }
        scene.Draw(r, ActorLayer::GroundEffects);
        {
            ProfileScope sorting(ProfileMetric::RendererSort);
            std::stable_sort(objects.begin(),
                             objects.end(),
                             [](const Actor* a, const Actor* b)
                             {
                                 const Vec2 pa = a->WorldPosition(), pb = b->WorldPosition();
                                 return pa.x + pa.y < pb.x + pb.y;
                             });
        }
        for (const Actor* actor : objects)
        {
            actor->Draw(r);
        }
    }
    else
    {
        scene.Draw(r, ActorLayer::Ground);
        scene.Draw(r, ActorLayer::Shadows);
        scene.Draw(r, ActorLayer::GroundEffects);

        struct Item
        {
            float depth;
            Actor* actor;
        };

        std::vector<Item> items;
        for (Actor* actor : scene.Collect(ActorLayer::World))
        {
            Vec2 p = actor->WorldPosition();
            const RenderFootprint box = actor->Footprint();
            float depth = p.x + p.y + (box.occluder ? (box.w + box.d) * 0.5f : 0);
            items.push_back({depth, actor});
        }
        std::stable_sort(items.begin(),
                         items.end(),
                         [](const Item& a, const Item& b)
                         {
                             return a.depth < b.depth;
                         });

        Profiler::Get().Count(ProfileCounter::WorldCandidates, items.size());
        {
            ProfileScope occlusion(ProfileMetric::RendererOcclusion);

            // A footprint, not its center, decides whether an actor is behind a building.
            struct Bounds
            {
                float left, top, right, bottom;
                float screenLeft, screenTop, screenRight, screenBottom;
            };

            std::vector<Bounds> bounds;
            bounds.reserve(items.size());
            for (const Item& item : items)
            {
                Vec2 p;
                if (item.actor->Footprint().occluder)
                {
                    const RenderFootprint box = item.actor->Footprint();
                    Vec2 origin = item.actor->WorldPosition();
                    Vec2 left = Project(origin.x, origin.y + box.d);
                    Vec2 right = Project(origin.x + box.w, origin.y);
                    Vec2 top = Project(origin.x, origin.y, box.h);
                    Vec2 bottom = Project(origin.x + box.w, origin.y + box.d);
                    bounds.push_back({origin.x,
                                      origin.y,
                                      origin.x + box.w,
                                      origin.y + box.d,
                                      left.x - 6,
                                      top.y - 16,
                                      right.x + 6,
                                      bottom.y + 6});
                    continue;
                }
                p = item.actor->WorldPosition();
                Vec2 screen = Project(p.x, p.y);
                bounds.push_back({p.x,
                                  p.y,
                                  p.x,
                                  p.y,
                                  screen.x - 40 * view.scale / 30,
                                  screen.y - 100 * view.scale / 30,
                                  screen.x + 40 * view.scale / 30,
                                  screen.y + 12});
            }
            // Remove offscreen geometry before building the occlusion graph.
            size_t visibleCount = 0;
            for (size_t i = 0; i < items.size(); ++i)
            {
                const Bounds& b = bounds[i];
                if (b.screenRight < -64 || b.screenLeft > width + 64 || b.screenBottom < -64 ||
                    b.screenTop > height + 64)
                {
                    continue;
                }
                items[visibleCount] = items[i];
                bounds[visibleCount] = bounds[i];
                ++visibleCount;
            }
            Profiler::Get().Count(ProfileCounter::WorldVisibleActors, visibleCount);
            Profiler::Get().Count(ProfileCounter::WorldCulledActors, items.size() - visibleCount);
            items.resize(visibleCount);
            bounds.resize(visibleCount);

            // Sweep screen X: disjoint objects cannot constrain one another.
            std::vector<size_t> sweep(items.size());
            std::iota(sweep.begin(), sweep.end(), size_t{0});
            std::sort(sweep.begin(),
                      sweep.end(),
                      [&](size_t a, size_t b)
                      {
                          return bounds[a].screenLeft < bounds[b].screenLeft;
                      });
            std::vector<std::vector<size_t>> after(items.size());
            std::vector<int> incoming(items.size(), 0);
            for (size_t u = 0; u < sweep.size(); ++u)
            {
                size_t i = sweep[u];
                const Bounds& a = bounds[i];
                for (size_t v = u + 1; v < sweep.size(); ++v)
                {
                    Profiler::Get().Count(ProfileCounter::OcclusionPairTests);
                    size_t j = sweep[v];
                    const Bounds& b = bounds[j];
                    if (b.screenLeft > a.screenRight)
                    {
                        break;
                    }
                    if ((!items[i].actor->Footprint().occluder &&
                         !items[j].actor->Footprint().occluder) ||
                        a.screenBottom < b.screenTop || b.screenBottom < a.screenTop)
                    {
                        continue;
                    }
                    bool aBehind = a.right <= b.left || a.bottom <= b.top;
                    bool bBehind = b.right <= a.left || b.bottom <= a.top;
                    if (aBehind == bBehind)
                    {
                        continue;
                    }
                    size_t first = aBehind ? i : j, second = aBehind ? j : i;
                    Profiler::Get().Count(ProfileCounter::OcclusionEdges);
                    after[first].push_back(second);
                    ++incoming[second];
                }
            }
            std::vector<Item> ordered;
            ordered.reserve(items.size());
            std::vector<bool> drawn(items.size(), false);
            std::priority_queue<size_t, std::vector<size_t>, std::greater<size_t>> ready;
            for (size_t i = 0; i < items.size(); ++i)
            {
                if (incoming[i] == 0)
                {
                    ready.push(i);
                }
            }
            size_t fallback = 0;
            while (ordered.size() < items.size())
            {
                while (!ready.empty() && drawn[ready.top()])
                {
                    ready.pop();
                }
                size_t next;
                if (!ready.empty())
                {
                    next = ready.top();
                    ready.pop();
                }
                else
                {
                    Profiler::Get().Count(ProfileCounter::OcclusionCycleFallbacks);
                    // Preserve the original deterministic cycle fallback.
                    while (drawn[fallback])
                    {
                        ++fallback;
                    }
                    next = fallback;
                }
                drawn[next] = true;
                ordered.push_back(items[next]);
                for (size_t later : after[next])
                {
                    if (--incoming[later] == 0 && !drawn[later])
                    {
                        ready.push(later);
                    }
                }
            }
            items.swap(ordered);
        }
        for (const Item& item : items)
        {
            item.actor->Draw(r);
        }
    }
    scene.Draw(r, ActorLayer::Effects);
    FinishWorld(time);
    scene.Draw(r, ActorLayer::Hud);
    scene.Draw(r, ActorLayer::Overlay);
    Flush();
}
