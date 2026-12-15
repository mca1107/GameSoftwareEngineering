#pragma once
#include <cmath>
#include <string>
#include <cstdint>
#include <vector>
#include <map>
#include "Dependencies/glew/include/GL/glew.h"

constexpr float HudScale = 1.15f;

struct Vec2
{
    float x, y;

    Vec2(float px = 0, float py = 0) : x(px), y(py)
    {
    }
};

class SceneGraph;

// World units and viewport parameters; height is independent of groundScale.
struct RenderView
{
    Vec2 camera;
    int width, height;
    float scale;
    float groundScale = 1;
};

struct RenderFootprint
{
    float w = 0, d = 0, h = 0;
    bool occluder = false;
};

enum class SceneOrdering
{
    Footprint,
    Depth
};

// Shared diamond projection for chapter minimaps, including future chapters.
inline Vec2 ProjectMinimap(Vec2 world, Vec2 panelOrigin, float scale = 1)
{
    return {panelOrigin.x + 109 + (world.x - world.y) * 2 * scale,
            panelOrigin.y + 38 + (world.x + world.y) * 1.65f * scale};
}

struct Color
{
    float r, g, b, a;

    Color(float pr = 1, float pg = 1, float pb = 1, float pa = 1) : r(pr), g(pg), b(pb), a(pa)
    {
    }
};

inline int FacingFromMovement(Vec2 delta, int previous = 0)
{
    if (std::abs(delta.x) + std::abs(delta.y) < 0.0001f)
    {
        return previous;
    }
    float horizontal = delta.x - delta.y, vertical = delta.x + delta.y;
    // Retain the current axis near a diagonal to avoid frame-to-frame flicker.
    const float bias = 1.2f;
    if ((previous == 1 || previous == 2) && std::abs(vertical) < std::abs(horizontal) * bias)
    {
        return horizontal < 0 ? 1 : 2;
    }
    if ((previous == 0 || previous == 3) && std::abs(horizontal) < std::abs(vertical) * bias)
    {
        return vertical < 0 ? 3 : 0;
    }
    return std::abs(horizontal) > std::abs(vertical) ? (horizontal < 0 ? 1 : 2)
                                                     : (vertical < 0 ? 3 : 0);
}

// Mesh forward is +Y; encode sixteen world-space headings after the four legacy views.
inline int CreatureFacingFromMovement(Vec2 delta, int previous = 4)
{
    if (std::abs(delta.x) + std::abs(delta.y) < 0.0001f)
    {
        return previous;
    }
    const float step = 6.283185307f / 16;
    float yaw = std::atan2(delta.y, delta.x) - 1.570796327f;
    if (previous >= 4)
    {
        float difference = std::remainder(yaw - (previous - 4) * step, 6.283185307f);
        if (std::abs(difference) <= step * 0.55f)
        {
            return previous;
        }
    }
    int sector = static_cast<int>(std::round(yaw / step));
    return 4 + (sector % 16 + 16) % 16;
}

// Existing shader/VBO renderer extended with batched screen-space primitives.
class Renderer
{
public:
    Renderer(int width, int height);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool IsInitialized() const
    {
        return m_Initialized;
    }

    static Vec2 ProjectWorld(const RenderView& view, Vec2 position, float height = 0);
    void DrawScene(SceneGraph& scene, const RenderView& view, float time, SceneOrdering ordering);
    void Resize(int width, int height);
    void Begin(float time = 0);
    void BeginProfileFrame();
    void EndProfileFrame();
    enum class Model
    {
        Wall,
        Creature,
        Crate,
        Plant,
        Stone,
        Axe,
        Rose,
        CreatureStride,
        CreatureUpright,
        CreatureUprightStride,
        Merchant,
        Count
    };
    void DrawModelCentered(Model model, Vec2 center, float scale, float angle);
    void DrawModel(Model model, Vec2 origin, float scale = 1, float angle = 0, float opacity = 1);
    void AggressiveCreature(Vec2 origin,
                            float scale,
                            float upright,
                            float walkPhase,
                            bool faceLeft,
                            bool aggressive,
                            int facing = -1,
                            bool bear = false,
                            float* top = nullptr);
    bool BeginShadows();
    void EndShadows();
    void FinishWorld(float time);
    void Surface(Vec2 a,
                 Vec2 b,
                 Vec2 c,
                 Vec2 d,
                 Color color,
                 int material,
                 float u,
                 float v,
                 Vec2 uvOrigin = Vec2());
    void Character(Vec2 feet,
                   float scale,
                   int direction,
                   int frame,
                   bool caretaker,
                   Color tint = Color(),
                   bool running = false);
    bool ResourceMesh(const std::string& name,
                      Vec2 origin,
                      float width,
                      float depth,
                      float height,
                      int direction = -1,
                      float angle = 0,
                      Color tint = Color(),
                      float* top = nullptr);
    void Flush();
    // Solid UI geometry only; the polygon is a star-shaped, non-overlapping fan.
    void SetPolygonClip(const std::vector<Vec2>& polygon = {});
    void Triangle(Vec2 a, Vec2 b, Vec2 c, Color color);
    void Quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color color);
    void Rect(float x, float y, float width, float height, Color color);
    void Ellipse(Vec2 center, float rx, float ry, Color color);
    void Line(Vec2 a, Vec2 b, float width, Color color);
    void Text(float x,
              float y,
              const std::wstring& text,
              Color color = Color(),
              float scale = 1,
              bool centered = false,
              bool verticallyCentered = false,
              bool bottomRight = false);
    std::vector<std::wstring> WrapText(const std::wstring& text, float width, float scale);
    // Flush before changing the transform; menu pages use this for hinge animation.
    void SetWorldMirrored(bool mirrored);
    void SetUiTransform(Vec2 origin = Vec2(), float scaleX = 1, float scaleY = 1, float shearY = 0);
    void DrawSolidRect(float x, float y, float z, float size, float r, float g, float b, float a);

private:
    void DrawTriangles(GLsizei count, bool postProcess);
    GLuint m_ProfileQueries[8] = {};
    bool m_ProfilePending[8] = {};
    std::uint64_t m_ProfileFrameIds[8] = {};
    int m_ProfileActive = -1;

    struct Vertex
    {
        float x, y, u, v, r, g, b, a;
        float material = 0;
    };

    struct TextImage
    {
        GLuint texture = 0;
        int width = 0, height = 0;
    };

    GLuint CompileShaders(const wchar_t* vertex = L"SolidRect.vs",
                          const wchar_t* fragment = L"SolidRect.fs");
    TextImage MakeText(const std::wstring& text);
    void Submit(const Vertex* vertices, size_t count, GLuint texture, int textureMode = 1);
    void CreateTargets();
    void DeleteTargets();
    void PostPass(
        GLuint target, GLuint source, int mode, float dx = 0, float dy = 0, float time = 0);
    void CreateCharacterAtlas();
    void CreateModels();
    void LoadResourceMeshes();

    struct ResourceVertex
    {
        float x, y, z, r, g, b, a;
    };

    std::map<std::string, std::vector<ResourceVertex>> m_ResourceMeshes;

    struct ResourceProjection
    {
        std::vector<Vertex> vertices;
        GLuint vao = 0, vbo = 0;
        float left = 0, right = 0, top = 0, bottom = 0;
    };

    std::map<std::string, ResourceProjection> m_ResourceProjections;
    GLint m_ModelOrigin = -1, m_ModelTint = -1, m_MirrorX = -1;
    bool m_WorldMirrored = false;
    std::vector<Vertex> m_Models[static_cast<int>(Model::Count)];
    float m_Time = 0;
    Vec2 m_UiOrigin;
    float m_UiScaleX = 1, m_UiScaleY = 1, m_UiShearY = 0;
    std::vector<Vertex> m_UiVertices;
    GLuint m_PostProgram = 0;
    GLuint m_Targets[4] = {}, m_Images[4] = {};
    GLuint m_CharacterAtlas = 0;
    bool m_EffectsReady = false;
    bool m_Initialized = false;
    int m_Width = 1, m_Height = 1;
    GLuint m_Program = 0, m_VBO = 0, m_VAO = 0;
    GLint m_Viewport = -1, m_Textured = -1;
    std::vector<Vertex> m_Vertices;
    std::vector<Vec2> m_PolygonClip;
    Vec2 m_ClipCenter;
    std::map<std::wstring, TextImage> m_Text;
};
