#pragma once
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>

// Stable identifiers and explicit units are the public profiling schema.
enum class ProfileMetric
{
    FramePresent,
    AppUpdate,
    SceneUpdate,
    SceneCollect,
    Chapter1Update,
    Chapter1Render,
    Chapter1Terrain,
    Chapter1Occlusion,
    Chapter1AI,
    Chapter1Collision,
    Chapter1LineOfSight,
    Chapter1UI,
    Chapter2Update,
    Chapter2Render,
    Chapter2Terrain,
    Chapter2Sort,
    Chapter2Collision,
    Chapter2LineOfSight,
    Chapter2Pathfinding,
    Chapter2Generation,
    Chapter2UI,
    RendererSubmit,
    RendererPostProcess,
    RendererTextRasterize,
    RendererTextWrap,
    RendererAtlas,
    RendererModels,
    RendererTargets,
    CacheLoad,
    CacheSave,
    BookRender,
    InventoryRender,
    Chapter2AI,
    Chapter2Projectiles,
    RendererModelDraw,
    RendererCharacterDraw,
    RendererScene,
    RendererOcclusion,
    RendererSort,
    Count
};

enum class ProfileCounter
{
    DrawCalls,
    GeometryDrawCalls,
    PostProcessDrawCalls,
    SubmittedVertices,
    BufferUploadBytes,
    TextureBindCalls,
    FramebufferBindCalls,
    FlushCalls,
    TextCacheHits,
    TextCacheMisses,
    CacheHits,
    CacheMisses,
    CacheReadBytes,
    CacheWriteBytes,
    ActorUpdateVisits,
    ActorCollectVisits,
    ActorDrawCalls,
    SceneCollectedActors,
    WorldCandidates,
    WorldVisibleActors,
    WorldCulledActors,
    OcclusionPairTests,
    OcclusionEdges,
    OcclusionCycleFallbacks,
    GpuQuerySkipped,
    TextureUploadBytes,
    RenderTargetAllocationBytes,
    Count
};

class Profiler
{
public:
    using Clock = std::chrono::steady_clock;
    static Profiler& Get();
    bool Enabled() const;
    void BeginFrame(const char* screen, int chapter, int width, int height);
    void EndFrame();
    std::uint64_t FrameId() const;
    void AddTime(ProfileMetric metric, double milliseconds);
    void Count(ProfileCounter counter, std::uint64_t amount = 1);
    void GpuResult(std::uint64_t frameId, double milliseconds);
    void Shutdown();

private:
    Profiler();
    ~Profiler();
    Profiler(const Profiler&) = delete;
    Profiler& operator=(const Profiler&) = delete;
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};

class ProfileScope
{
public:
    explicit ProfileScope(ProfileMetric metric)
        : m_Metric(metric), m_Enabled(Profiler::Get().Enabled())
    {
        if (m_Enabled)
        {
            m_Start = Profiler::Clock::now();
        }
    }

    ~ProfileScope()
    {
        if (m_Enabled)
        {
            Profiler::Get().AddTime(
                m_Metric,
                std::chrono::duration<double, std::milli>(Profiler::Clock::now() - m_Start)
                    .count());
        }
    }

    ProfileScope(const ProfileScope&) = delete;
    ProfileScope& operator=(const ProfileScope&) = delete;

private:
    ProfileMetric m_Metric;
    bool m_Enabled;
    Profiler::Clock::time_point m_Start;
};
