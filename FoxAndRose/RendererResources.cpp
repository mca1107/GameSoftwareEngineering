#include "stdafx.h"
#include "Renderer.h"
#include <windows.h>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <cstring>

void Renderer::LoadResourceMeshes()
{
    wchar_t executable[32768]{};
    DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
    if (!length || length >= 32768)
    {
        return;
    }
    std::wstring directory(executable, length);
    directory =
        directory.substr(0, directory.find_last_of(L"\\/") + 1) + L"Resources\\FAR_LowPoly_Kit\\";
    auto load = [&](const wchar_t* file)
    {
        std::ifstream input((directory + file).c_str(), std::ios::binary);
        char magic[8]{};
        std::uint32_t count = 0;
        input.read(magic, 8);
        input.read(reinterpret_cast<char*>(&count), 4);
        if (!input || std::memcmp(magic, "FARMESH1", 8) != 0 || count > 1024)
        {
            std::cerr << "Resources: mesh library missing/invalid; using procedural fallback.\n";
            return false;
        }
        decltype(m_ResourceMeshes) loaded;
        for (std::uint32_t i = 0; i < count; ++i)
        {
            std::uint32_t nameSize = 0, vertices = 0;
            input.read(reinterpret_cast<char*>(&nameSize), 4);
            input.read(reinterpret_cast<char*>(&vertices), 4);
            if (!input || !nameSize || nameSize > 128 || !vertices || vertices > 100000 ||
                vertices % 3)
            {
                return false;
            }
            std::string name(nameSize, '\0');
            input.read(&name[0], nameSize);
            std::vector<ResourceVertex> mesh(vertices);
            input.read(reinterpret_cast<char*>(mesh.data()), vertices * sizeof(ResourceVertex));
            if (!input)
            {
                return false;
            }
            for (const auto& vertex : mesh)
            {
                if (!std::isfinite(vertex.x) || !std::isfinite(vertex.y) ||
                    !std::isfinite(vertex.z))
                {
                    return false;
                }
            }
            loaded.emplace(name, std::move(mesh));
        }
        for (auto& entry : loaded)
        {
            m_ResourceMeshes[entry.first] = std::move(entry.second);
        }
        return true;
    };
    load(L"meshes.far");
    load(L"architecture.far");
    load(L"chapter1.far");
    load(L"wilderness_exit.far");
    load(L"story_creatures.far");
    std::cout << "Resources: loaded " << m_ResourceMeshes.size() << " mesh frames.\n";
}

bool Renderer::ResourceMesh(const std::string& name,
                            Vec2 origin,
                            float width,
                            float depth,
                            float height,
                            int direction,
                            float angle,
                            Color tint,
                            float* top)
{
    auto source = m_ResourceMeshes.find(name);
    if (source == m_ResourceMeshes.end())
    {
        return false;
    }
    // The cache stores local projected triangles, never screen/camera positions.
    std::ostringstream key;
    key << name << ':' << width << ':' << depth << ':' << height << ':' << direction;
    auto found = m_ResourceProjections.find(key.str());
    if (found == m_ResourceProjections.end())
    {
        struct Face
        {
            Vertex vertices[3];
            float depth = 0;
        };

        std::vector<Face> faces;
        faces.reserve(source->second.size() / 3);
        const float yaw[] = {-0.785398f, 0.785398f, -2.356194f, 2.356194f};
        float rotation = direction >= 4   ? (direction - 4) * (6.283185307f / 16)
                         : direction >= 0 ? yaw[direction]
                                          : 0;
        float cs = std::cos(rotation), sn = std::sin(rotation);
        const auto& mesh = source->second;
        for (size_t i = 0; i < mesh.size(); i += 3)
        {
            Face face;
            for (int j = 0; j < 3; ++j)
            {
                const auto& v = mesh[i + j];
                float x = (v.x * cs - v.y * sn) * width;
                float y = (v.x * sn + v.y * cs) * depth;
                float z = v.z * height;
                face.vertices[j] = {x - y, (x + y) * 0.5f - z, 0, 0, v.r, v.g, v.b, v.a};
                face.depth += x + y + 2 * z;
            }
            faces.push_back(face);
        }
        std::stable_sort(faces.begin(),
                         faces.end(),
                         [](const Face& a, const Face& b)
                         {
                             return a.depth < b.depth;
                         });
        ResourceProjection projected;
        projected.vertices.reserve(mesh.size());
        for (const auto& face : faces)
        {
            projected.vertices.insert(projected.vertices.end(), face.vertices, face.vertices + 3);
            for (const Vertex& vertex : face.vertices)
            {
                projected.left = (std::min)(projected.left, vertex.x);
                projected.right = (std::max)(projected.right, vertex.x);
                projected.top = (std::min)(projected.top, vertex.y);
                projected.bottom = (std::max)(projected.bottom, vertex.y);
            }
        }
        // Static scenery is uploaded once. Repeated crate layers only change the origin.
        if (m_Initialized && m_ModelOrigin >= 0 && m_ModelTint >= 0 &&
            (name.compare(0, 9, "Chapter1/") == 0 || name.compare(0, 9, "WildExit/") == 0 ||
             name == "Pine" || name == "RoundTree"))
        {
            glGenVertexArrays(1, &projected.vao);
            glGenBuffers(1, &projected.vbo);
            glBindVertexArray(projected.vao);
            glBindBuffer(GL_ARRAY_BUFFER, projected.vbo);
            glBufferData(GL_ARRAY_BUFFER,
                         projected.vertices.size() * sizeof(Vertex),
                         projected.vertices.data(),
                         GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1,
                                  2,
                                  GL_FLOAT,
                                  GL_FALSE,
                                  sizeof(Vertex),
                                  reinterpret_cast<void*>(offsetof(Vertex, u)));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2,
                                  4,
                                  GL_FLOAT,
                                  GL_FALSE,
                                  sizeof(Vertex),
                                  reinterpret_cast<void*>(offsetof(Vertex, r)));
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3,
                                  1,
                                  GL_FLOAT,
                                  GL_FALSE,
                                  sizeof(Vertex),
                                  reinterpret_cast<void*>(offsetof(Vertex, material)));
            glBindVertexArray(m_VAO);
            glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
        }
        if (m_ResourceProjections.size() >= 1024)
        {
            // Evict one entry, not every cached model in a single frame.
            const auto& evicted = m_ResourceProjections.begin()->second;
            if (evicted.vbo)
                glDeleteBuffers(1, &evicted.vbo);
            if (evicted.vao)
                glDeleteVertexArrays(1, &evicted.vao);
            m_ResourceProjections.erase(m_ResourceProjections.begin());
        }
        found = m_ResourceProjections.emplace(key.str(), std::move(projected)).first;
    }
    const auto& projection = found->second;
    if (angle == 0 && m_UiOrigin.x == 0 && m_UiOrigin.y == 0 && m_UiScaleX == 1 &&
        m_UiScaleY == 1 && m_UiShearY == 0)
    {
        if (top)
            *top = origin.y + projection.top;
        if (origin.x + projection.right < 0 || origin.x + projection.left > m_Width ||
            origin.y + projection.bottom < 0 || origin.y + projection.top > m_Height)
            return true;
        if (projection.vao && projection.vbo)
        {
            Flush(); // Preserve the existing painter order across CPU and cached geometry.
            glUseProgram(m_Program);
            glUniform2f(m_Viewport, static_cast<float>(m_Width), static_cast<float>(m_Height));
            glUniform1i(m_MirrorX, m_WorldMirrored ? 1 : 0);
            glUniform2f(m_ModelOrigin, origin.x, origin.y);
            glUniform4f(m_ModelTint, tint.r, tint.g, tint.b, tint.a);
            glUniform1i(m_Textured, 0);
            glUniform1f(glGetUniformLocation(m_Program, "u_Time"), m_Time);
            glBindVertexArray(projection.vao);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(projection.vertices.size()));
            glUniform2f(m_ModelOrigin, 0, 0);
            glUniform4f(m_ModelTint, 1, 1, 1, 1);
            glBindVertexArray(m_VAO);
            glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
            return true;
        }
        if (origin.x + projection.left >= 0 && origin.x + projection.right <= m_Width &&
            origin.y + projection.top >= 0 && origin.y + projection.bottom <= m_Height)
        {
            const size_t start = m_Vertices.size();
            m_Vertices.resize(start + projection.vertices.size());
            Vertex* output = m_Vertices.data() + start;
            const Vertex* input = projection.vertices.data();
            for (size_t i = 0; i < projection.vertices.size(); ++i)
            {
                Vertex vertex = input[i];
                vertex.x += origin.x;
                vertex.y += origin.y;
                vertex.r *= tint.r;
                vertex.g *= tint.g;
                vertex.b *= tint.b;
                vertex.a *= tint.a;
                output[i] = vertex;
            }
            return true;
        }
        // Skip triangles wholly outside the viewport before uploading their vertices.
        for (size_t i = 0; i < projection.vertices.size(); i += 3)
        {
            const Vertex* triangle = projection.vertices.data() + i;
            bool left = true, right = true, above = true, below = true;
            for (int j = 0; j < 3; ++j)
            {
                const float x = origin.x + triangle[j].x, y = origin.y + triangle[j].y;
                left &= x < 0;
                right &= x > m_Width;
                above &= y < 0;
                below &= y > m_Height;
            }
            if (left || right || above || below)
                continue;
            for (int j = 0; j < 3; ++j)
            {
                Vertex vertex = triangle[j];
                vertex.x += origin.x;
                vertex.y += origin.y;
                vertex.r *= tint.r;
                vertex.g *= tint.g;
                vertex.b *= tint.b;
                vertex.a *= tint.a;
                m_Vertices.push_back(vertex);
            }
        }
        return true;
    }
    float cs = std::cos(angle), sn = std::sin(angle);
    if (top)
    {
        *top = origin.y;
    }
    for (Vertex vertex : projection.vertices)
    {
        float x = vertex.x, y = vertex.y;
        vertex.x = origin.x + x * cs - y * sn;
        vertex.y = origin.y + x * sn + y * cs;
        if (top)
        {
            *top = (std::min)(*top, vertex.y);
        }
        vertex.r *= tint.r;
        vertex.g *= tint.g;
        vertex.b *= tint.b;
        vertex.a *= tint.a;
        m_Vertices.push_back(vertex);
    }
    return true;
}
