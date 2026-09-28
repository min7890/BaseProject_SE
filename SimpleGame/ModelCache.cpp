#include "stdafx.h"
#include "ModelCache.h"
#include "Renderer.h"
#include "Profiler.h"
#include <Windows.h>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <utility>

namespace
{
const char* kCache = "Cache/level_one_models_v1.txt";
}

bool ModelCache::Initialize()
{
    PROFILE_SCOPE("model_cache.initialize");
    m_Loaded = Load();
    m_Saved = false;
    if (!m_Loaded)
    {
        Build();
        m_Saved = Save();
    }
    Profiler::Get().Gauge("model_cache_loaded_from_disk", m_Loaded ? 1 : 0);
    Profiler::Get().Gauge("model_cache_saved_to_disk", m_Saved ? 1 : 0);
    return m_Loaded || m_Saved;
}

bool ModelCache::Load()
{
    PROFILE_SCOPE("model_cache.load");
    std::ifstream input(kCache);
    std::string signature;
    int version = 0, count = 0;
    if (!(input >> signature >> version >> count) || signature != "LEVEL_ONE_MODELS" ||
        version != 1 || count != Count)
        return false;

    std::array<std::vector<Part>, Count> models;
    for (auto& model : models)
    {
        int size = 0;
        if (!(input >> size) || size < 1 || size > 256)
            return false;
        for (int i = 0; i < size; ++i)
        {
            Part p;
            if (!(input >> p.shape >> p.x >> p.y >> p.width >> p.height >> p.r >> p.g >> p.b >>
                  p.a >> p.swing))
                return false;
            const float values[] = {p.x, p.y, p.width, p.height, p.r, p.g, p.b, p.a, p.swing};
            for (float value : values)
                if (!std::isfinite(value) || std::fabs(value) > 2048)
                    return false;
            if (p.shape < 0 || p.shape > 2 || p.width <= 0 || p.height <= 0 || p.r < 0 || p.r > 1 ||
                p.g < 0 || p.g > 1 || p.b < 0 || p.b > 1 || p.a < 0 || p.a > 1)
                return false;
            model.push_back(p);
        }
    }
    input >> std::ws;
    if (!input.eof())
        return false;
    m_Models = std::move(models);
    return true;
}

bool ModelCache::Save() const
{
    PROFILE_SCOPE("model_cache.save");
    if (!CreateDirectoryW(L"Cache", NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
        return false;
    std::ofstream output("Cache/level_one_models_v1.tmp", std::ios::trunc);
    output << "LEVEL_ONE_MODELS 1 " << Count << '\n' << std::setprecision(9);
    for (const auto& model : m_Models)
    {
        output << model.size() << '\n';
        for (const Part& p : model)
            output << p.shape << ' ' << p.x << ' ' << p.y << ' ' << p.width << ' ' << p.height
                   << ' ' << p.r << ' ' << p.g << ' ' << p.b << ' ' << p.a << ' ' << p.swing
                   << '\n';
    }
    output.flush();
    if (!output)
        return false;
    output.close();
    return MoveFileExW(L"Cache/level_one_models_v1.tmp",
                       L"Cache/level_one_models_v1.txt",
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
}

void ModelCache::Build()
{
    PROFILE_SCOPE("model_cache.build");
    for (auto& model : m_Models)
        model.clear();
    // Shape 0: rectangle, 1: ellipse, 2: diamond.
    m_Models[Player] = {{1, 0, 0, 33, 10, 0.01f, 0.02f, 0.03f, 0.45f, 0},
                        {0, -6, 9, 7, 18, 0.12f, 0.10f, 0.09f, 1, 3},
                        {0, 6, 9, 7, 18, 0.12f, 0.10f, 0.09f, 1, -3},
                        {2, 0, 27, 32, 42, 0.12f, 0.22f, 0.35f, 1, 0},
                        {0, 0, 29, 22, 29, 0.25f, 0.42f, 0.59f, 1, 0},
                        {0, 0, 24, 25, 4, 0.40f, 0.24f, 0.10f, 1, 0},
                        {0, -15, 29, 6, 22, 0.24f, 0.34f, 0.43f, 1, -2},
                        {0, 15, 29, 6, 22, 0.24f, 0.34f, 0.43f, 1, 2},
                        {1, 0, 51, 20, 22, 0.76f, 0.59f, 0.43f, 1, 0},
                        {1, -1, 58, 22, 11, 0.13f, 0.11f, 0.12f, 1, 0},
                        {0, 20, 28, 4, 32, 0.80f, 0.81f, 0.76f, 1, 2}};
    m_Models[Wolf] = {{1, 0, 0, 44, 12, 0.01f, 0.02f, 0.03f, 0.4f, 0},
                      {0, -10, 8, 5, 16, 0.19f, 0.22f, 0.25f, 1, 3},
                      {0, 11, 8, 5, 16, 0.19f, 0.22f, 0.25f, 1, -3},
                      {1, 0, 21, 39, 22, 0.34f, 0.38f, 0.44f, 1, 0},
                      {2, -22, 24, 25, 10, 0.26f, 0.31f, 0.37f, 1, 0},
                      {1, 19, 28, 22, 19, 0.37f, 0.41f, 0.47f, 1, 0},
                      {2, 16, 39, 10, 14, 0.25f, 0.29f, 0.35f, 1, 0},
                      {1, 25, 30, 4, 4, 0.96f, 0.31f, 0.12f, 1, 0}};
    m_Models[Slime] = {{1, 0, 0, 39, 10, 0.01f, 0.02f, 0.03f, 0.4f, 0},
                       {1, 0, 16, 34, 29, 0.20f, 0.48f, 0.35f, 0.94f, 0},
                       {1, -5, 23, 15, 10, 0.41f, 0.68f, 0.46f, 0.65f, 0},
                       {1, -7, 19, 4, 4, 0.90f, 0.94f, 0.55f, 1, 0},
                       {1, 7, 19, 4, 4, 0.90f, 0.94f, 0.55f, 1, 0}};
    m_Models[Tree] = {{1, 9, 0, 55, 16, 0.01f, 0.02f, 0.03f, 0.35f, 0},
                      {0, 0, 26, 11, 53, 0.26f, 0.17f, 0.10f, 1, 0},
                      {0, -3, 26, 2, 45, 0.13f, 0.09f, 0.06f, 1, 0},
                      {1, -15, 51, 44, 36, 0.09f, 0.24f, 0.16f, 1, 0},
                      {1, 16, 59, 48, 42, 0.12f, 0.29f, 0.17f, 1, 0},
                      {1, -4, 79, 48, 42, 0.15f, 0.33f, 0.20f, 1, 0},
                      {1, -12, 86, 19, 11, 0.24f, 0.43f, 0.25f, 0.8f, 0}};
    m_Models[Rock] = {{1, 4, 0, 41, 13, 0.01f, 0.02f, 0.03f, 0.4f, 0},
                      {1, 0, 13, 34, 28, 0.31f, 0.34f, 0.37f, 1, 0},
                      {2, -4, 21, 26, 14, 0.47f, 0.48f, 0.45f, 1, 0}};
    m_Models[Loot] = {{1, 0, 0, 19, 7, 0.02f, 0.02f, 0.03f, 0.5f, 0},
                      {2, 0, 11, 18, 23, 0.95f, 0.67f, 0.17f, 1, 0},
                      {1, -2, 15, 5, 5, 1, 0.94f, 0.60f, 1, 0}};
}

void ModelCache::Draw(Renderer& renderer,
                      Kind kind,
                      float x,
                      float y,
                      float phase,
                      float scale,
                      float opacity,
                      bool hideWeapon) const
{
    ProfileScope detail("model_cache.draw_submit", Profiler::Get().Detailed());
    Profiler::Get().Count("model_draw_requests");
    for (const Part& p : m_Models[kind])
    {
        // The last cached player part is the idle weapon; the level draws its animated replacement.
        if (kind == Player && hideWeapon && &p == &m_Models[kind].back())
            continue;
        float dx = x + (p.x + std::sin(phase) * p.swing) * scale;
        if (p.shape == 0)
            renderer.DrawSolidRect(dx,
                                   y + p.y * scale,
                                   0,
                                   p.width * scale,
                                   p.height * scale,
                                   p.r,
                                   p.g,
                                   p.b,
                                   p.a * opacity);
        else if (p.shape == 1)
            renderer.DrawCircle(dx,
                                y + p.y * scale,
                                0,
                                p.width * scale,
                                p.height * scale,
                                p.r,
                                p.g,
                                p.b,
                                p.a * opacity);
        else
            renderer.DrawDiamond(dx,
                                 y + p.y * scale,
                                 0,
                                 p.width * scale,
                                 p.height * scale,
                                 p.r,
                                 p.g,
                                 p.b,
                                 p.a * opacity);
    }
}
