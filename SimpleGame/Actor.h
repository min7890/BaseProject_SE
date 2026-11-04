#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <cmath>

class Renderer;
class SceneGraph;

struct Vec2
{
    float x;
    float y;

    Vec2(float px = 0, float py = 0) : x(px), y(py)
    {
    }
};

// Game ground axes correspond to Blender (Y, X). Atlas view zero faces world -X.
// Return fractional quarter turns; interpolate along the shortest angular path.
inline float ModelDirection(Vec2 heading, float previous, float dt)
{
    if (heading.x * heading.x + heading.y * heading.y < 0.000001f)
        return previous;
    const Vec2 forward(-1, 0);
    const float dot = forward.x * heading.x + forward.y * heading.y;
    const float cross = forward.x * heading.y - forward.y * heading.x;
    const float target = std::atan2(cross, dot) / 1.57079632679f;
    const float delta = std::remainder(target - previous, 4.0f);
    return std::remainder(previous + delta * (1 - std::exp(-12 * dt)), 4.0f);
}

enum class ActorLayer
{
    Ground,
    World,
    Overlay,
    UI
};

// One logical placed object. Primitive body parts are rendered by its draw callback.
class Actor
{
  public:
    using Id = std::uint64_t;
    using UpdateFunction = std::function<void(Actor&, float)>;
    using RenderFunction = std::function<void(const Actor&, Renderer&)>;
    using VisibilityFunction = std::function<bool()>;

    explicit Actor(Vec2 localPosition = Vec2());
    virtual ~Actor();
    Actor(const Actor&) = delete;
    Actor& operator=(const Actor&) = delete;

    Id GetId() const;
    Actor* GetParent() const;
    const std::vector<std::unique_ptr<Actor>>& GetChildren() const;
    Vec2 GetLocalPosition() const;
    Vec2 GetWorldPosition() const;
    void SetLocalPosition(Vec2 value);
    void SetWorldPosition(Vec2 value);
    void SetActive(bool value);
    bool IsActive() const;
    void SetVisible(bool value);
    bool IsVisible() const;
    void SetLayer(ActorLayer value);
    ActorLayer GetLayer() const;
    void SetDepthOffset(float value);
    float GetDepth() const;
    void BeginHitReaction(Vec2 attackerPosition);
    void ResetHitReaction();
    bool IsKnockedBack() const;
    float GetHitOpacity() const;

    std::string name;
    UpdateFunction onUpdate;
    RenderFunction onRender;
    VisibilityFunction visibility;
    // Per-draw culling does not hide children whose bounds may still be visible.
    VisibilityFunction culling;
    // Optional collision policy for combat knockback, supplied by the owning scene.
    std::function<bool(Vec2)> canOccupy;

  protected:
    virtual void Update(float deltaTime);
    virtual void Render(Renderer& renderer) const;

  private:
    friend class SceneGraph;
    void UpdateHitReaction(float deltaTime);
    Vec2 m_HitDirection;
    float m_HitRemaining = 0;
    float m_KnockbackRemaining = 0;
    // Keep movement locked for the entire update that consumes the final knockback step.
    bool m_KnockbackAppliedThisUpdate = false;
    Id m_Id = 0;
    Actor* m_Parent = nullptr;
    SceneGraph* m_Scene = nullptr;
    std::vector<std::unique_ptr<Actor>> m_Children;
    Vec2 m_Position;
    ActorLayer m_Layer = ActorLayer::World;
    float m_DepthOffset = 0;
    bool m_Active = true;
    bool m_Visible = true;
    bool m_Destroyed = false;
};
