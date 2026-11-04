#include "stdafx.h"
#include "ModelCache.h"
#include "Renderer.h"
#include "Profiler.h"

// The shared Renderer owns the pre-baked resource atlas. Both levels reference the same
// immutable models; no primitive model generation or disk writes happen during startup.
bool ModelCache::Initialize(const Renderer& renderer)
{
    m_Loaded = renderer.HasResourceAtlas();
    m_Saved = false;
    return m_Loaded;
}

void ModelCache::Draw(Renderer& renderer,
                      Kind kind,
                      float x,
                      float y,
                      float phase,
                      float scale,
                      float opacity,
                      bool hideWeapon,
                      float direction) const
{
    ProfileScope detail("model_cache.draw_submit", Profiler::Get().Detailed());
    const char* resources[] = {
        "Human_7H", "Wolf", "Tiger", "Tree_Oak", "Rock_Limestone", "Black_Crystal_Cluster"};
    renderer.DrawResource(resources[kind], x, y, scale, phase, direction, opacity);
}
