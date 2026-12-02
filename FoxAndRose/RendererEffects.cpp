#include "stdafx.h"
#include "Profiler.h"
#include "Renderer.h"
#include "AssetCache.h"
#include <algorithm>
#include <cmath>
#include <iostream>

void Renderer::DeleteTargets()
{
    Profiler::Get().Count(ProfileCounter::FramebufferBindCalls);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(4, m_Targets);
    glDeleteTextures(4, m_Images);
    for (int i = 0; i < 4; ++i)
    {
        m_Targets[i] = 0;
        m_Images[i] = 0;
    }
    m_EffectsReady = false;
}

void Renderer::CreateTargets()
{
    ProfileScope profileScope(ProfileMetric::RendererTargets);
    DeleteTargets();
    if (!m_PostProgram)
        return;
    Profiler::Get().Count(ProfileCounter::RenderTargetAllocationBytes,
                          static_cast<std::uint64_t>(m_Width) * m_Height * 8 * 4);
    glGenFramebuffers(4, m_Targets);
    glGenTextures(4, m_Images);
    for (int i = 0; i < 4; ++i)
    {
        Profiler::Get().Count(ProfileCounter::TextureBindCalls);
        glBindTexture(GL_TEXTURE_2D, m_Images[i]);
        glTexImage2D(
            GL_TEXTURE_2D, 0, GL_RGBA16F, m_Width, m_Height, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        Profiler::Get().Count(ProfileCounter::FramebufferBindCalls);
        glBindFramebuffer(GL_FRAMEBUFFER, m_Targets[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_Images[i], 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            std::cerr << "Post-processing target unavailable; using direct rendering.\n";
            DeleteTargets();
            return;
        }
    }
    Profiler::Get().Count(ProfileCounter::FramebufferBindCalls);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    m_EffectsReady = true;
}

void Renderer::PostPass(GLuint target, GLuint source, int mode, float dx, float dy, float time)
{
    ProfileScope profileScope(ProfileMetric::RendererPostProcess);
    Profiler::Get().Count(ProfileCounter::FramebufferBindCalls);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glViewport(0, 0, m_Width, m_Height);
    glUseProgram(m_PostProgram);
    glBindVertexArray(m_VAO);
    glActiveTexture(GL_TEXTURE0);
    Profiler::Get().Count(ProfileCounter::TextureBindCalls);
    glBindTexture(GL_TEXTURE_2D, source);
    glActiveTexture(GL_TEXTURE1);
    Profiler::Get().Count(ProfileCounter::TextureBindCalls);
    glBindTexture(GL_TEXTURE_2D, mode == 3 ? m_Images[3] : 0);
    glUniform1i(glGetUniformLocation(m_PostProgram, "u_Source"), 0);
    glUniform1i(glGetUniformLocation(m_PostProgram, "u_Bloom"), 1);
    glUniform1i(glGetUniformLocation(m_PostProgram, "u_Mode"), mode);
    glUniform2f(glGetUniformLocation(m_PostProgram, "u_Direction"), dx, dy);
    glUniform1f(glGetUniformLocation(m_PostProgram, "u_Time"), time);
    DrawTriangles(3, true);
    glActiveTexture(GL_TEXTURE0);
}

bool Renderer::BeginShadows()
{
    Flush();
    if (!m_EffectsReady)
        return false;
    Profiler::Get().Count(ProfileCounter::FramebufferBindCalls);
    glBindFramebuffer(GL_FRAMEBUFFER, m_Targets[1]);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    // Overlapping projected silhouettes form a union, instead of becoming progressively black.
    glBlendEquation(GL_MAX);
    return true;
}

void Renderer::EndShadows()
{
    if (!m_EffectsReady)
        return;
    Flush();
    glBlendEquation(GL_FUNC_ADD);
    glDisable(GL_BLEND);
    PostPass(m_Targets[2], m_Images[1], 0, 1.6f / m_Width, 0);
    PostPass(m_Targets[3], m_Images[2], 0, 0, 1.6f / m_Height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    PostPass(m_Targets[0], m_Images[3], 1);
}

void Renderer::FinishWorld(float time)
{
    Flush();
    if (m_EffectsReady)
    {
        glDisable(GL_BLEND);
        PostPass(m_Targets[1], m_Images[0], 2);
        PostPass(m_Targets[2], m_Images[1], 0, 3.0f / m_Width, 0);
        PostPass(m_Targets[3], m_Images[2], 0, 0, 3.0f / m_Height);
        PostPass(0, m_Images[0], 3, 0, 0, time);
    }
    Profiler::Get().Count(ProfileCounter::FramebufferBindCalls);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::Surface(
    Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color t, int material, float u, float v, Vec2 uvOrigin)
{
    const float m = static_cast<float>(material);
    Vertex vertices[] = {{a.x, a.y, 0, 0, t.r, t.g, t.b, t.a, m},
                         {b.x, b.y, u, 0, t.r, t.g, t.b, t.a, m},
                         {c.x, c.y, u, v, t.r, t.g, t.b, t.a, m},
                         {a.x, a.y, 0, 0, t.r, t.g, t.b, t.a, m},
                         {c.x, c.y, u, v, t.r, t.g, t.b, t.a, m},
                         {d.x, d.y, 0, v, t.r, t.g, t.b, t.a, m}};
    for (auto& vertex : vertices)
    {
        vertex.u += uvOrigin.x;
        vertex.v += uvOrigin.y;
    }
    m_Vertices.insert(m_Vertices.end(), vertices, vertices + 6);
}

void Renderer::CreateCharacterAtlas()
{
    ProfileScope profileScope(ProfileMetric::RendererAtlas);
    // Bake a reusable RGBA sprite sheet once: 8 frames x 4 directions x 2 outfits.
    // This remains replaceable by authored art without changing the animation state machine.
    const int oldWidth = m_Width, oldHeight = m_Height;
    m_Width = 512;
    m_Height = 768;
    constexpr unsigned CharacterVersion = 12;
    std::vector<unsigned char> cachedPixels;
    if (AssetCache::Load(L"fox-atlas.bin", CharacterVersion, 512 * 768 * 4, cachedPixels))
    {
        Profiler::Get().Count(ProfileCounter::TextureUploadBytes, cachedPixels.size());
        glGenTextures(1, &m_CharacterAtlas);
        Profiler::Get().Count(ProfileCounter::TextureBindCalls);
        glBindTexture(GL_TEXTURE_2D, m_CharacterAtlas);
        glTexImage2D(GL_TEXTURE_2D,
                     0,
                     GL_RGBA8,
                     512,
                     768,
                     0,
                     GL_RGBA,
                     GL_UNSIGNED_BYTE,
                     cachedPixels.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_Width = oldWidth;
        m_Height = oldHeight;
        return;
    }
    // Increment the version when procedural character art or atlas dimensions change.
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glGenTextures(1, &m_CharacterAtlas);
    Profiler::Get().Count(ProfileCounter::TextureBindCalls);
    glBindTexture(GL_TEXTURE_2D, m_CharacterAtlas);
    glTexImage2D(
        GL_TEXTURE_2D, 0, GL_RGBA8, m_Width, m_Height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    Profiler::Get().Count(ProfileCounter::FramebufferBindCalls);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_CharacterAtlas, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
    {
        glViewport(0, 0, m_Width, m_Height);
        glDisable(GL_BLEND);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        for (int outfit = 0; outfit < 2; ++outfit)
            for (int direction = 0; direction < 4; ++direction)
                for (int frame = 0; frame < 8; ++frame)
                {
                    float phase = frame == 0 ? 0 : (frame - 1) * 6.2831853f / 7;
                    float stride = frame == 0 ? 0 : std::sin(phase) * 6;
                    float x = frame * 64.0f + 32, y = (outfit * 4 + direction) * 96.0f + 85;
                    float bob = frame == 0 ? 0 : std::abs(std::cos(phase)) * 1.5f;
                    Color dark{0.09f, 0.13f, 0.15f}, skin{0.64f, 0.51f, 0.39f};
                    Color coat = outfit ? Color(0.32f, 0.49f, 0.48f) : Color(0.62f, 0.76f, 0.35f);
                    const Color fur{0.76f, 0.32f, 0.12f}, furLight{0.94f, 0.48f, 0.19f};
                    const Color tip{0.12f, 0.09f, 0.085f}, scarf{0.73f, 0.12f, 0.12f};
                    const bool side = direction == 1 || direction == 2;
                    float facing = direction == 1 ? -1.0f : 1.0f;
                    auto drawTail = [&](bool back)
                    {
                        // A curved, tapered oval stays within the atlas cell in every walk frame.
                        float tailSide = side ? -facing : 0.0f;
                        float sway = stride * 0.25f;
                        auto tailPoint = [&](float t, float edge)
                        {
                            float curve = std::sin(t * 3.14159265f);
                            float radius = (side ? 5.2f : 4.8f) * curve;
                            if (!side)
                            {
                                return Vec2{x + sway * t + edge * radius,
                                            y - (back ? 0.0f : bob) - 29 + 15 * t};
                            }
                            // Equal horizontal and downward travel gives a 45-degree hanging tail.
                            // Offset both edges perpendicular to its centerline.
                            return Vec2{x + tailSide * (6 + 15 * t + edge * radius * 0.7071f),
                                        y - bob - 29 + 15 * t - edge * radius * 0.7071f +
                                            sway * curve};
                        };

                        for (int segment = 0; segment < 24; ++segment)
                        {
                            float start = segment / 24.0f;
                            float end = (segment + 1) / 24.0f;
                            Color shade = segment >= 21 ? tip : fur;
                            Quad(tailPoint(start, -1),
                                 tailPoint(end, -1),
                                 tailPoint(end, 1),
                                 tailPoint(start, 1),
                                 shade);

                            if (segment < 21)
                            {
                                Quad(tailPoint(start, -0.65f),
                                     tailPoint(end, -0.65f),
                                     tailPoint(end, 0),
                                     tailPoint(start, 0),
                                     furLight);
                            }
                        }
                    };

                    if (!outfit && direction != 3)
                    {
                        drawTail(false);
                    }

                    if (!outfit)
                    {
                        const Color clothShadow{0.43f, 0.54f, 0.27f};
                        const Color clothLight{0.77f, 0.86f, 0.48f};
                        const Color pants{0.27f, 0.34f, 0.38f};
                        const Color pantsLight{0.43f, 0.50f, 0.53f};
                        // Start each leg inside the sweatshirt; the torso covers the moving hip joints.
                        for (int leg = 0; leg < 2; ++leg)
                        {
                            float sign = leg == 0 ? -1.0f : 1.0f;
                            float swing = stride * sign * (side ? facing : 1.0f);
                            float hipOffset = side ? sign * 2 * facing : sign * 5.0f;
                            Vec2 hip{x + hipOffset, y - bob - 33};
                            Vec2 knee{x + (side ? 0 : hipOffset) + swing * 0.5f, y - 14};
                            Vec2 foot{x + (side ? 0 : hipOffset) + swing, y - 3};
                            Color fabric = side && leg == 0 ? Color(0.22f, 0.28f, 0.32f) : pants;
                            Line(hip, knee, 10.0f, fabric);
                            Ellipse(knee, 4.5f, 5, fabric);
                            Line(knee, foot, 8.2f, fabric);
                            float seam = side ? -facing * 2 : sign * 2.5f;
                            Line({hip.x + seam, hip.y + 2}, {knee.x + seam, knee.y}, 1, pantsLight);
                            Line({knee.x + seam, knee.y},
                                 {foot.x + seam * 0.6f, foot.y - 3},
                                 1,
                                 pantsLight);
                            Rect(foot.x - 3.85f, foot.y - 4, 7.7f, 3.85f, dark);
                            Ellipse(
                                {foot.x + (side ? facing * 2 : sign), foot.y + 1}, 5.8f, 3.4f, tip);
                            Line({foot.x - 4.3f, foot.y + 3},
                                 {foot.x + 5.3f, foot.y + 3},
                                 1,
                                 pantsLight);
                        }
                        y -= bob;
                        auto drawSleeve = [&](int arm)
                        {
                            float sign = arm == 0 ? -1.0f : 1.0f;
                            Vec2 shoulder{x + (side ? sign * 2 * facing : sign * 9.1f), y - 48};
                            Vec2 elbow{x + (side ? stride * sign * facing * 0.4f : sign * 12.7f),
                                       y - 39 - (side ? 0 : stride * sign * 0.25f)};
                            Vec2 wrist{x + (side ? stride * sign * facing * 0.65f : sign * 11.9f),
                                       y - 31 - (side ? 0 : stride * sign * 0.4f)};
                            Color sleeve = side && arm == 0 ? clothShadow : coat;
                            Line(shoulder, elbow, 8.2f, sleeve);
                            Ellipse(shoulder, 4.3f, 4.8f, sleeve);
                            Ellipse(elbow, 3.85f, 4.3f, sleeve);
                            Line(elbow, wrist, 7.3f, sleeve);
                            Line({shoulder.x - 1, shoulder.y + 2},
                                 {elbow.x - 1, elbow.y - 1},
                                 1,
                                 clothLight);
                            Rect(wrist.x - 3.85f, wrist.y - 2, 7.7f, 3.85f, clothShadow);
                            Ellipse({wrist.x, wrist.y + 2}, 2.7f, 3.3f, tip);
                        };
                        if (side)
                        {
                            drawSleeve(0);
                        }
                        float bodyWidth = side ? 7.1f : 10.0f;
                        // Match Rose's torso proportions while keeping the fox head and leg scale.
                        Ellipse({x - (side ? facing * 3 : 0), y - 51},
                                side ? 7.6f : 11.9f,
                                7,
                                clothShadow);
                        Ellipse({x - (side ? facing * 3 : 0), y - 52},
                                side ? 6.5f : 10.0f,
                                5,
                                clothLight);
                        Quad({x - bodyWidth, y - 51},
                             {x + bodyWidth, y - 51},
                             {x + bodyWidth + 2, y - 27},
                             {x - bodyWidth - 2, y - 27},
                             coat);
                        Ellipse({x, y - 30}, bodyWidth + 2, 4, coat);
                        float shadedEdge = side ? -facing : 1.0f;
                        Quad({x + shadedEdge * (bodyWidth - 2), y - 48},
                             {x + shadedEdge * bodyWidth, y - 48},
                             {x + shadedEdge * (bodyWidth + 1), y - 30},
                             {x + shadedEdge * (bodyWidth - 2), y - 31},
                             clothShadow);
                        Line({x - bodyWidth + 2, y - 39},
                             {x - bodyWidth + 2, y - 33},
                             1,
                             clothLight);

                        Rect(x - bodyWidth, y - 29, bodyWidth * 2, 4, clothShadow);
                        Line({x - bodyWidth + 1, y - 28},
                             {x + bodyWidth - 1, y - 28},
                             1,
                             clothLight);
                        if (direction != 3)
                        {
                            float pocketX = x + (side ? facing * 3 : 0);
                            float pocketWidth = side ? 3.0f : 5.0f;
                            Quad({pocketX - pocketWidth, y - 37},
                                 {pocketX + pocketWidth, y - 37},
                                 {pocketX + pocketWidth + 1, y - 31},
                                 {pocketX - pocketWidth - 1, y - 31},
                                 clothShadow);
                            Line({pocketX - pocketWidth, y - 36},
                                 {pocketX - pocketWidth - 1, y - 32},
                                 1,
                                 clothLight);
                            Line({pocketX + pocketWidth, y - 36},
                                 {pocketX + pocketWidth + 1, y - 32},
                                 1,
                                 clothLight);
                            for (int cord = -1; cord <= 1; cord += 2)
                            {
                                if (side && cord < 0)
                                {
                                    continue;
                                }
                                float cordX = x + (side ? facing * 3 : cord * 3.0f);
                                Line({cordX, y - 48},
                                     {cordX + cord * 0.5f, y - 42},
                                     1,
                                     {0.88f, 0.88f, 0.67f});
                            }
                        }
                        else
                        {
                            // Folded hood lies over the upper back, leaving the lower back free.
                            Ellipse({x, y - 47}, 8, 7, clothShadow);
                            Ellipse({x, y - 48}, 6.5f, 5.5f, coat);
                            Line({x - 4, y - 44}, {x + 3, y - 43}, 1, clothLight);
                        }
                        // Only the near sleeve overlays the side-view body.
                        if (side)
                        {
                            drawSleeve(1);
                        }
                        else
                        {
                            drawSleeve(0);
                            drawSleeve(1);
                        }
                    }
                    else
                    {
                        for (int leg = 0; leg < 2; ++leg)
                        {
                            float sign = leg == 0 ? -1.0f : 1.0f;
                            Vec2 hip{x + sign * 5, y - 26},
                                knee{x + sign * 5 + stride * sign * 0.4f, y - 13};
                            Vec2 foot{x + sign * 5 + stride * sign, y - 2};
                            Line(hip, knee, 7, dark);
                            Line(knee, foot, 6, {0.18f, 0.22f, 0.22f});
                            Rect(foot.x - 4, foot.y - 2, 9, 4, {0.07f, 0.09f, 0.1f});
                            Rect(knee.x - 3, knee.y - 2, 6, 4, {0.31f, 0.34f, 0.3f});
                        }
                        y -= bob;
                        Quad({x - 10, y - 53},
                             {x + 10, y - 53},
                             {x + 12, y - 26},
                             {x - 11, y - 26},
                             dark);
                        Quad({x - 8, y - 52},
                             {x + 8, y - 52},
                             {x + 10, y - 29},
                             {x - 9, y - 29},
                             coat);
                        Rect(x - 8, y - 32, 17, 4, {0.19f, 0.22f, 0.18f});
                        for (int arm = 0; arm < 2; ++arm)
                        {
                            float sign = arm == 0 ? -1.0f : 1.0f;
                            Vec2 shoulder{x + sign * 10, y - 49},
                                elbow{x + sign * 13, y - 39 - stride * sign * 0.4f};
                            Vec2 hand{x + sign * 12, y - 30 - stride * sign * 0.6f};
                            Line(shoulder, elbow, outfit ? 6.0f : 9.0f, coat);
                            Line(elbow, hand, outfit ? 5.0f : 8.0f, coat);
                            Ellipse(hand, 3, 4, dark);
                            Rect(shoulder.x - 3, shoulder.y - 2, 6, 5, {0.4f, 0.43f, 0.37f});
                        }
                    }
                    Ellipse({x, y - 61}, 8, 10, outfit ? skin : fur);
                    if (outfit)
                    {
                        Ellipse({x, y - 67}, 9, 5, {0.19f, 0.23f, 0.22f});
                    }
                    if (!outfit)
                    {
                        auto drawEar = [&](float center,
                                           float halfWidth,
                                           float height,
                                           float lean,
                                           bool inner,
                                           Color color)
                        {
                            Vec2 left{x + center - halfWidth, y - 64};
                            Vec2 right{x + center + halfWidth, y - 64};
                            Vec2 peak{x + center + lean, y - 64 - height};
                            Triangle(left, right, peak, color);

                            if (inner)
                            {
                                Triangle({x + center - halfWidth * 0.45f, y - 66},
                                         {x + center + halfWidth * 0.45f, y - 66},
                                         {peak.x, peak.y + 4},
                                         {0.9f, 0.58f, 0.4f});
                            }

                            // Follow the ear edges so the dark tip remains pointed in each view.
                            Triangle(peak,
                                     {peak.x + (left.x - peak.x) * 0.24f, peak.y + height * 0.24f},
                                     {peak.x + (right.x - peak.x) * 0.24f, peak.y + height * 0.24f},
                                     tip);
                        };

                        if (side)
                        {
                            // The far ear is smaller and darker; the near ear defines the profile.
                            drawEar(
                                facing * 4, 2.8f, 11, facing * 1.5f, false, {0.49f, 0.23f, 0.12f});
                            drawEar(-facing * 3, 4.5f, 14, facing * 2, true, fur);
                        }
                        else
                        {
                            for (int ear = -1; ear <= 1; ear += 2)
                            {
                                // The back view shows outer fur, never the pink inner surface.
                                drawEar(ear * 5.0f,
                                        5.0f,
                                        14,
                                        ear * 1.5f,
                                        direction != 3,
                                        direction == 3 ? Color(0.62f, 0.28f, 0.12f) : fur);
                            }
                        }

                        // Paint the skull over the ear roots to merge their silhouettes.
                        Ellipse({x, y - 62},
                                side ? 8.0f : 9.0f,
                                10,
                                direction == 3 ? Color(0.68f, 0.29f, 0.12f) : fur);
                        Ellipse({x - 1.5f, y - 63}, side ? 5.5f : 6.5f, 7.5f, furLight);
                        if (!side)
                        {
                            Triangle({x - 7, y - 62}, {x - 10, y - 57}, {x - 5, y - 55}, fur);
                            Triangle({x + 7, y - 62}, {x + 10, y - 57}, {x + 5, y - 55}, fur);
                        }
                        // Uncovered fox head; hair remains hidden in every direction.
                    }
                    if (!outfit && direction != 3)
                    {
                        const Color muzzle(0.95f, 0.89f, 0.73f);
                        if (side)
                        {
                            Ellipse({x + facing * 7, y - 57}, 5, 3.5f, muzzle);
                            Triangle({x + facing * 8, y - 60},
                                     {x + facing * 16, y - 57},
                                     {x + facing * 8, y - 54},
                                     muzzle);
                            Ellipse({x + facing * 15, y - 57.5f}, 2, 1.6f, tip);
                        }
                        else
                        {
                            Ellipse({x - 3, y - 56.5f}, 4.5f, 3.5f, muzzle);
                            Ellipse({x + 3, y - 56.5f}, 4.5f, 3.5f, muzzle);
                            Ellipse({x, y - 57.5f}, 2.2f, 1.6f, tip);
                        }
                    }
                    if (direction != 3)
                    {
                        float eyeX = x + (side ? facing * 5 : 0);
                        if (outfit)
                        {
                            Rect(eyeX - 6, y - 63, side ? 7.0f : 12.0f, 4, dark);
                            Rect(eyeX - 4, y - 62, side ? 4.0f : 8.0f, 1, {0.65f, 0.85f, 0.8f});
                            Rect(x - 4 + (side ? facing * 4 : 0),
                                 y - 57,
                                 8,
                                 5,
                                 {0.28f, 0.34f, 0.32f});
                        }
                        else
                        {
                            auto drawEye = [&](float eyeX)
                            {
                                Ellipse({eyeX, y - 63}, 2.3f, 1.8f, {0.91f, 0.64f, 0.23f});
                                Ellipse({eyeX, y - 63}, 0.65f, 1.6f, tip);
                                Ellipse({eyeX - 0.6f, y - 63.6f}, 0.6f, 0.6f, {1, 0.95f, 0.8f});
                            };
                            drawEye(x + (side ? facing * 3 : -3.5f));
                            if (!side)
                            {
                                drawEye(x + 3.5f);
                            }
                        }
                    }
                    if (outfit)
                    {
                        Line({x - 8, y - 51}, {x + 7, y - 46}, 4, {0.78f, 0.63f, 0.3f});
                        if (direction == 3)
                        {
                            Rect(x - 8, y - 51, 16, 21, {0.25f, 0.31f, 0.24f});
                            Rect(x - 6, y - 47, 12, 5, {0.37f, 0.42f, 0.31f});
                            Rect(x - 5, y - 37, 10, 5, {0.19f, 0.24f, 0.2f});
                        }
                        else
                        {
                            float packX = x + (side ? -facing * 10 : -11);
                            Rect(packX - 3, y - 48, 6, 16, {0.25f, 0.31f, 0.24f});
                            Rect(x + 3, y - 42, 4.0f, 5, Color(0.4f, 0.43f, 0.37f));
                            Line({x - 1, y - 47}, {x - 1, y - 33}, 1, {0.77f, 0.64f, 0.44f});
                        }
                    }
                    if (!outfit)
                    {
                        // Hair remains part of the character setting, but is hidden in game.
                        float trailing = side ? -facing : -1.0f;
                        float scarfWidth = side ? 8.0f : 11.0f;
                        Ellipse({x, y - 51.5f}, scarfWidth, 4.5f, {0.46f, 0.07f, 0.08f});
                        Ellipse({x, y - 53}, scarfWidth, 3.5f, scarf);
                        Quad({x + trailing * 6 - 2, y - 52},
                             {x + trailing * 6 + 2, y - 52},
                             {x + trailing * 14 + stride * 0.25f + 2, y - 39},
                             {x + trailing * 14 + stride * 0.25f - 2, y - 39},
                             scarf);
                        Line({x - scarfWidth + 3, y - 53},
                             {x + scarfWidth - 3, y - 53},
                             1,
                             {0.85f, 0.22f, 0.18f});
                    }

                    if (!outfit && direction == 3)
                    {
                        // Rear tail hangs from the lower back; the front view draws it behind the legs.
                        drawTail(true);
                    }
                }
        Flush();
        cachedPixels.resize(512 * 768 * 4);
        glReadPixels(0, 0, 512, 768, GL_RGBA, GL_UNSIGNED_BYTE, cachedPixels.data());
        AssetCache::Save(
            L"fox-atlas.bin", CharacterVersion, cachedPixels.data(), cachedPixels.size());
    }
    else
    {
        std::cerr << "Character sprite atlas allocation failed.\n";
        m_Initialized = false;
    }
    Profiler::Get().Count(ProfileCounter::FramebufferBindCalls);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    m_Width = oldWidth;
    m_Height = oldHeight;
    glViewport(0, 0, m_Width, m_Height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::Character(
    Vec2 feet, float scale, int direction, int frame, bool caretaker, Color tint, bool running)
{
    ProfileScope profileScope(ProfileMetric::RendererCharacterDraw);
    std::string resource = caretaker ? "Cat/" : "Fox/";
    resource += frame ? (running ? "Run/" : "Walk/") : "Idle/";
    resource += std::to_string(frame ? (frame - 1) % 8 : int(m_Time * 4) % 8);
    if (ResourceMesh(resource, feet, 81 * scale, 81 * scale, 81 * scale, direction, 0, tint))
    {
        return;
    }
    Flush();
    direction = (std::max)(0, (std::min)(3, direction));
    frame = (std::max)(0, (std::min)(7, frame));
    // Fox artwork is 78 units tall; Rose's model is 81. Match their world-space height.
    if (!caretaker)
    {
        scale *= 81.0f / 78.0f;
    }
    float x = feet.x - 32 * scale, y = feet.y - 85 * scale, w = 64 * scale, h = 96 * scale;
    float u = frame / 8.0f, uu = (frame + 1) / 8.0f;
    int row = (caretaker ? 4 : 0) + direction;
    float v = 1 - row / 8.0f, vv = 1 - (row + 1) / 8.0f;
    Vertex vertices[] = {{x, y, u, v, 1, 1, 1, 1},
                         {x + w, y, uu, v, 1, 1, 1, 1},
                         {x + w, y + h, uu, vv, 1, 1, 1, 1},
                         {x, y, u, v, 1, 1, 1, 1},
                         {x + w, y + h, uu, vv, 1, 1, 1, 1},
                         {x, y + h, u, vv, 1, 1, 1, 1}};
    for (Vertex& vertex : vertices)
    {
        vertex.r = tint.r;
        vertex.g = tint.g;
        vertex.b = tint.b;
        vertex.a = tint.a;
    }
    Submit(vertices, 6, m_CharacterAtlas, 2);
}
