#include "stdafx.h"
#include "Actor.h"
#include "Renderer.h"
#include "Profiler.h"
#include <algorithm>
#include <cmath>

namespace
{
constexpr float kHitDuration = 0.64f;
constexpr float kBlinkInterval = 0.08f;
constexpr float kKnockbackDuration = 0.24f;
constexpr float kKnockbackDistance = 0.55f;
} // namespace

Actor::Actor(Vec2 localPosition) : m_Position(localPosition)
{
}

Actor::~Actor() = default;

Actor::Id Actor::GetId() const
{
    return m_Id;
}

Actor* Actor::GetParent() const
{
    return m_Parent;
}

const std::vector<std::unique_ptr<Actor>>& Actor::GetChildren() const
{
    return m_Children;
}

Vec2 Actor::GetLocalPosition() const
{
    return m_Position;
}

Vec2 Actor::GetWorldPosition() const
{
    Vec2 parent = m_Parent ? m_Parent->GetWorldPosition() : Vec2();
    return Vec2(parent.x + m_Position.x, parent.y + m_Position.y);
}

void Actor::SetLocalPosition(Vec2 value)
{
    m_Position = value;
}

void Actor::SetWorldPosition(Vec2 value)
{
    Vec2 parent = m_Parent ? m_Parent->GetWorldPosition() : Vec2();
    m_Position = Vec2(value.x - parent.x, value.y - parent.y);
}

void Actor::SetActive(bool value)
{
    m_Active = value;
}

bool Actor::IsActive() const
{
    return m_Active && !m_Destroyed && (!m_Parent || m_Parent->IsActive());
}

void Actor::SetVisible(bool value)
{
    m_Visible = value;
}

bool Actor::IsVisible() const
{
    return IsActive() && m_Visible && (!visibility || visibility()) &&
           (!m_Parent || m_Parent->IsVisible());
}

void Actor::SetLayer(ActorLayer value)
{
    m_Layer = value;
}

ActorLayer Actor::GetLayer() const
{
    return m_Layer;
}

void Actor::SetDepthOffset(float value)
{
    m_DepthOffset = value;
}

float Actor::GetDepth() const
{
    Vec2 world = GetWorldPosition();
    return world.x + world.y + m_DepthOffset;
}

void Actor::Update(float deltaTime)
{
    m_KnockbackAppliedThisUpdate = m_KnockbackRemaining > 0;
    UpdateHitReaction(deltaTime);
    if (onUpdate)
        onUpdate(*this, deltaTime);
}

void Actor::Render(Renderer& renderer) const
{
    const float previousOpacity = renderer.GetOpacity();
    renderer.SetOpacity(previousOpacity * GetHitOpacity());
    if (onRender)
        onRender(*this, renderer);
    renderer.SetOpacity(previousOpacity);
}

void Actor::BeginHitReaction(Vec2 attackerPosition)
{
    const Vec2 position = GetWorldPosition();
    const float dx = position.x - attackerPosition.x;
    const float dy = position.y - attackerPosition.y;
    const float length = std::sqrt(dx * dx + dy * dy);
    m_HitDirection = length > 0.001f ? Vec2(dx / length, dy / length) : Vec2(1, 0);
    m_HitRemaining = kHitDuration;
    m_KnockbackRemaining = kKnockbackDuration;
    Profiler::Get().Count("combat_hit_reactions");
}

void Actor::ResetHitReaction()
{
    m_KnockbackAppliedThisUpdate = false;
    m_HitRemaining = 0;
    m_KnockbackRemaining = 0;
    m_HitDirection = Vec2();
}

bool Actor::IsKnockedBack() const
{
    return m_KnockbackRemaining > 0 || m_KnockbackAppliedThisUpdate;
}

float Actor::GetHitOpacity() const
{
    const int phase = static_cast<int>((kHitDuration - m_HitRemaining) / kBlinkInterval);
    const float opacity = m_HitRemaining > 0 && phase % 2 == 0 ? 0.35f : 1.0f;
    return opacity * (m_Parent ? m_Parent->GetHitOpacity() : 1.0f);
}

void Actor::UpdateHitReaction(float deltaTime)
{
    if (m_HitRemaining <= 0 && m_KnockbackRemaining <= 0)
        return;
    PROFILE_SCOPE("combat.hit_reaction_update");
    const float dt = (std::max)(0.0f, deltaTime);
    m_HitRemaining = (std::max)(0.0f, m_HitRemaining - dt);
    if (m_KnockbackRemaining <= 0)
        return;
    const float before = m_KnockbackRemaining / kKnockbackDuration;
    m_KnockbackRemaining = (std::max)(0.0f, m_KnockbackRemaining - dt);
    const float after = m_KnockbackRemaining / kKnockbackDuration;
    // Integrate an ease-out curve so distance is independent of the update rate.
    const float distance = kKnockbackDistance * (before * before - after * after);
    const int steps = static_cast<int>(distance / 0.05f) + 1;
    for (int i = 0; i < steps; ++i)
    {
        Vec2 position = GetWorldPosition();
        Vec2 next(position.x + m_HitDirection.x * distance / steps, position.y);
        if (!canOccupy || canOccupy(next))
            SetWorldPosition(next);
        position = GetWorldPosition();
        next = Vec2(position.x, position.y + m_HitDirection.y * distance / steps);
        if (!canOccupy || canOccupy(next))
            SetWorldPosition(next);
    }
}
