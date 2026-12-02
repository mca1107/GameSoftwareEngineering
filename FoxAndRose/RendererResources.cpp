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
        std::vector<Vertex> projected;
        projected.reserve(mesh.size());
        for (const auto& face : faces)
        {
            projected.insert(projected.end(), face.vertices, face.vertices + 3);
        }
        if (m_ResourceProjections.size() >= 1024)
        {
            m_ResourceProjections.clear();
        }
        found = m_ResourceProjections.emplace(key.str(), std::move(projected)).first;
    }
    float cs = std::cos(angle), sn = std::sin(angle);
    if (top)
    {
        *top = origin.y;
    }
    for (Vertex vertex : found->second)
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
