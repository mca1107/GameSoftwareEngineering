#include "stdafx.h"
#include "Profiler.h"
#include <windows.h>
#include <psapi.h>
#pragma comment(lib, "psapi.lib")
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <iomanip>
#include <iostream>
#include <locale>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

namespace
{
constexpr size_t MetricCount = static_cast<size_t>(ProfileMetric::Count);
constexpr size_t CounterCount = static_cast<size_t>(ProfileCounter::Count);
const char* const MetricNames[] = {"present",
                                   "app_update",
                                   "scene_update",
                                   "scene_collect",
                                   "chapter1_update",
                                   "chapter1_render",
                                   "chapter1_terrain",
                                   "chapter1_occlusion",
                                   "chapter1_ai",
                                   "chapter1_collision",
                                   "chapter1_line_of_sight",
                                   "chapter1_ui",
                                   "chapter2_update",
                                   "chapter2_render",
                                   "chapter2_terrain",
                                   "chapter2_sort",
                                   "chapter2_collision",
                                   "chapter2_line_of_sight",
                                   "chapter2_pathfinding",
                                   "chapter2_generation",
                                   "chapter2_ui",
                                   "renderer_submit",
                                   "renderer_post_process",
                                   "renderer_text_rasterize",
                                   "renderer_text_wrap",
                                   "renderer_atlas",
                                   "renderer_models",
                                   "renderer_targets",
                                   "cache_load",
                                   "cache_save",
                                   "book_render",
                                   "inventory_render",
                                   "chapter2_ai",
                                   "chapter2_projectiles",
                                   "renderer_model_draw",
                                   "renderer_character_draw",
                                   "renderer_scene",
                                   "renderer_occlusion",
                                   "renderer_sort"};
const char* const CounterNames[] = {"draw_calls",
                                    "geometry_draw_calls",
                                    "post_process_draw_calls",
                                    "submitted_vertices",
                                    "buffer_upload_bytes",
                                    "texture_bind_calls",
                                    "framebuffer_bind_calls",
                                    "flush_calls",
                                    "text_cache_hits",
                                    "text_cache_misses",
                                    "cache_hits",
                                    "cache_misses",
                                    "cache_read_bytes",
                                    "cache_write_bytes",
                                    "actor_update_visits",
                                    "actor_collect_visits",
                                    "actor_draw_calls",
                                    "scene_collected_actors",
                                    "world_candidates",
                                    "world_visible_actors",
                                    "world_culled_actors",
                                    "occlusion_pair_tests",
                                    "occlusion_edges",
                                    "occlusion_cycle_fallbacks",
                                    "gpu_query_skipped",
                                    "texture_upload_bytes",
                                    "render_target_allocation_bytes"};
static_assert(sizeof(MetricNames) / sizeof(*MetricNames) == MetricCount, "Metric schema mismatch");
static_assert(sizeof(CounterNames) / sizeof(*CounterNames) == CounterCount,
              "Counter schema mismatch");

bool Option(const char* name, const char* expected)
{
    char* value = nullptr;
    size_t size = 0;
    bool result = _dupenv_s(&value, &size, name) == 0 && value && std::string(value) == expected;
    std::free(value);
    return result;
}

struct Sample
{
    std::array<double, MetricCount> ms{};
    std::array<std::uint64_t, MetricCount> calls{};
    std::array<std::uint64_t, CounterCount> counters{};
};

struct Record
{
    bool gpu = false;
    std::uint64_t id = 0;
    std::uint64_t dropped = 0;
    std::uint64_t workingSetBytes = 0, privateBytes = 0;
    bool memoryValid = false;
    const char* screen = "unknown";
    int chapter = 0, width = 0, height = 0;
    double elapsedMs = 0, intervalMs = 0, cpuMs = 0, gpuMs = 0;
    Sample frame, between;
};

std::string Serialize(const Record& record)
{
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "Draw calls: " << record.frame.counters[static_cast<size_t>(ProfileCounter::DrawCalls)]
        << " | FPS: ";
    if (record.intervalMs > 0)
    {
        out << std::fixed << std::setprecision(1) << 1000.0 / record.intervalMs;
    }
    else
    {
        // The first frame has no preceding frame interval.
        out << "--";
    }
    out << '\n';
    return out.str();
}
}

struct Profiler::Impl
{
    bool enabled = !Option("FAR_PROFILE", "0");
    bool inFrame = false;
    Clock::time_point sessionStart = Clock::now(), start, previous;
    bool hasPrevious = false;
    Clock::time_point memoryTime{};
    std::uint64_t workingSetBytes = 0, privateBytes = 0;
    bool memoryValid = false;
    Record current;
    Sample pending;
    std::uint64_t nextId = 0, dropped = 0;
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Record> queue;
    bool stopping = false;
    std::thread worker;

    Impl()
    {
        if (enabled)
        {
            try
            {
                worker = std::thread(
                    [this]
                    {
                        Run();
                    });
            }
            catch (const std::system_error&)
            {
                enabled = false;
                std::cerr << "[profile] logger_thread_start_failed; profiling disabled\n";
            }
        }
    }

    void Enqueue(Record record)
    {
        // GPU timings remain internal; only display-frame summaries reach the console.
        if (record.gpu)
        {
            return;
        }
        std::lock_guard<std::mutex> lock(mutex);
        if (queue.size() >= 256)
        {
            ++dropped;
            return;
        }
        record.dropped = dropped;
        queue.push_back(std::move(record));
        wake.notify_one();
    }

    void Run()
    {
        for (;;)
        {
            Record record;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock,
                          [&]
                          {
                              return stopping || !queue.empty();
                          });
                if (queue.empty() && stopping)
                {
                    break;
                }
                record = std::move(queue.front());
                queue.pop_front();
            }
            // Console I/O never runs on the render thread. No log files are created.
            std::cout << Serialize(record) << std::flush;
        }
    }
};

Profiler& Profiler::Get()
{
    static Profiler profiler;
    return profiler;
}

Profiler::Profiler() : m_Impl(new Impl())
{
}

Profiler::~Profiler()
{
    Shutdown();
}

bool Profiler::Enabled() const
{
    return m_Impl->enabled;
}

std::uint64_t Profiler::FrameId() const
{
    return m_Impl->current.id;
}

void Profiler::BeginFrame(const char* screen, int chapter, int width, int height)
{
    if (!Enabled())
    {
        return;
    }
    auto& state = *m_Impl;
    state.current = {};
    state.current.id = ++state.nextId;
    state.current.screen = screen;
    state.current.chapter = chapter;
    state.current.width = width;
    state.current.height = height;
    state.start = Clock::now();
    state.current.elapsedMs =
        std::chrono::duration<double, std::milli>(state.start - state.sessionStart).count();
    if (state.hasPrevious)
    {
        state.current.intervalMs =
            std::chrono::duration<double, std::milli>(state.start - state.previous).count();
    }
    state.previous = state.start;
    state.hasPrevious = true;
    state.current.between = state.pending;
    state.pending = {};
    state.inFrame = true;
}

void Profiler::EndFrame()
{
    if (!Enabled() || !m_Impl->inFrame)
    {
        return;
    }
    const auto now = Clock::now();
    if (now - m_Impl->memoryTime >= std::chrono::seconds(1))
    {
        PROCESS_MEMORY_COUNTERS_EX memory{};
        memory.cb = sizeof(memory);
        m_Impl->memoryValid =
            GetProcessMemoryInfo(GetCurrentProcess(),
                                 reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
                                 sizeof(memory)) != FALSE;
        if (m_Impl->memoryValid)
        {
            m_Impl->workingSetBytes = memory.WorkingSetSize;
            m_Impl->privateBytes = memory.PrivateUsage;
        }
        m_Impl->memoryTime = now;
    }
    m_Impl->current.memoryValid = m_Impl->memoryValid;
    m_Impl->current.workingSetBytes = m_Impl->workingSetBytes;
    m_Impl->current.privateBytes = m_Impl->privateBytes;
    m_Impl->current.cpuMs =
        std::chrono::duration<double, std::milli>(Clock::now() - m_Impl->start).count();
    m_Impl->inFrame = false;
    m_Impl->Enqueue(m_Impl->current);
}

void Profiler::Count(ProfileCounter counter, std::uint64_t amount)
{
    if (!Enabled())
    {
        return;
    }
    Sample& sample = m_Impl->inFrame ? m_Impl->current.frame : m_Impl->pending;
    sample.counters[static_cast<size_t>(counter)] += amount;
}

void Profiler::AddTime(ProfileMetric metric, double milliseconds)
{
    if (!Enabled())
    {
        return;
    }
    Sample& sample = m_Impl->inFrame ? m_Impl->current.frame : m_Impl->pending;
    size_t index = static_cast<size_t>(metric);
    sample.ms[index] += milliseconds;
    ++sample.calls[index];
}

void Profiler::GpuResult(std::uint64_t frameId, double milliseconds)
{
    if (!Enabled())
    {
        return;
    }
    Record record;
    record.gpu = true;
    record.id = frameId;
    record.gpuMs = milliseconds;
    m_Impl->Enqueue(record);
}

void Profiler::Shutdown()
{
    if (!m_Impl || !m_Impl->worker.joinable())
    {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_Impl->mutex);
        m_Impl->stopping = true;
    }
    m_Impl->wake.notify_one();
    m_Impl->worker.join();
    m_Impl->enabled = false;
}
