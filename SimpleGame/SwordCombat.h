#pragma once

#include "Actor.h"
#include "Renderer.h"
#include <algorithm>
#include <cmath>

// Shared weapon geometry and timing for the village world and hunting level.
namespace SwordCombat
{
constexpr float Duration = 0.5f;
constexpr float Reach = 2.8f;
constexpr float HalfArc = 1.35f;
constexpr float HitPadding = 0.22f;

inline float Angle(float remaining)
{
    return -HalfArc + (1 - (std::max)(0.0f, remaining) / Duration) * (HalfArc * 2);
}

inline bool Hits(Vec2 origin, Vec2 facing, Vec2 target, float previous, float remaining)
{
    if (previous <= 0)
        return false;
    const float x = target.x - origin.x, y = target.y - origin.y;
    if (x * x + y * y > Reach * Reach)
        return false;
    const float angle = std::atan2(facing.x * y - facing.y * x, facing.x * x + facing.y * y);
    return angle >= Angle(previous) - HitPadding && angle <= Angle(remaining) + HitPadding;
}

template <typename Walkable> bool ClearLine(Vec2 from, Vec2 to, Walkable walkable)
{
    const float x = to.x - from.x, y = to.y - from.y;
    const int steps = (std::max)(1, int(std::ceil(std::sqrt(x * x + y * y) / 0.2f)));
    for (int i = 1; i <= steps; ++i)
    {
        const float t = float(i) / steps;
        if (!walkable(Vec2(from.x + x * t, from.y + y * t)))
            return false;
    }
    return true;
}

template <typename Project>
void Draw(Renderer& renderer, Vec2 position, Vec2 facing, float remaining, Project project)
{
    const float base = std::atan2(facing.y, facing.x);
    const float angle = base + (remaining > 0 ? Angle(remaining) : 0.6f);
    const auto tip = [&](float direction, float reach)
    {
        Vec2 point = project(Vec2(position.x + std::cos(direction) * reach,
                                  position.y + std::sin(direction) * reach));
        point.y += 26;
        return point;
    };
    if (remaining > 0)
        for (int i = 0; i < 8; ++i)
        {
            const float a = (std::max)(base - HalfArc, angle - i * 0.07f);
            const float b = (std::max)(base - HalfArc, a - 0.07f);
            const Vec2 p = tip(a, Reach), q = tip(b, Reach);
            const Vec2 u = tip(b, Reach * 0.65f), v = tip(a, Reach * 0.65f);
            const float quad[] = {p.x, p.y, q.x, q.y, u.x, u.y, v.x, v.y};
            renderer.DrawQuad(quad, 0.72f, 0.86f, 1.0f, 0.30f * (1 - i / 8.0f));
        }
    const Vec2 grip = tip(angle, 0.35f);
    const Vec2 end = tip(angle, remaining > 0 ? Reach : 1.6f);
    const float x = end.x - grip.x, y = end.y - grip.y;
    const float length = (std::max)(0.001f, std::sqrt(x * x + y * y));
    const Vec2 side(-y * 3 / length, x * 3 / length);
    const float blade[] = {grip.x + side.x,
                           grip.y + side.y,
                           end.x,
                           end.y,
                           end.x - side.x,
                           end.y - side.y,
                           grip.x - side.x,
                           grip.y - side.y};
    renderer.DrawQuad(blade, 0.80f, 0.88f, 0.94f, 1);
    renderer.DrawCircle(grip.x, grip.y, 0, 11, 8, 0.65f, 0.43f, 0.16f, 1);
}
} // namespace SwordCombat
