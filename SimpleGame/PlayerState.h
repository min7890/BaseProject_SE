#pragma once

#include "LevelWorld.h"
#include "Renderer.h"
#include <algorithm>

// One player across every scene. Scene switches must not restore HP or MP.
namespace PlayerState
{
constexpr float MaxMana = 100.0f;
constexpr float AttackManaCost = 12.0f;
constexpr float ManaRecoveryDelay = 0.65f;
constexpr float ManaRecoveryPerSecond = 18.0f;

struct State
{
    LevelWorld::Stats stats;
    int health = 100;
    int weaponBonus = 0;
    float mana = MaxMana;
    float manaDelay = 0;
};

inline State& Get()
{
    static State state;
    return state;
}

inline void RecoverMana(float dt)
{
    State& state = Get();
    state.manaDelay -= dt;
    if (state.manaDelay <= 0)
        state.mana = (std::min)(MaxMana, state.mana + dt * ManaRecoveryPerSecond);
}

inline void Restore()
{
    State& state = Get();
    state.health = state.stats.maxHealth;
    state.mana = MaxMana;
    state.manaDelay = 0;
}

inline void DrawBar(Renderer& renderer,
                    float x,
                    float y,
                    float value,
                    float maximum,
                    float red,
                    float green,
                    float blue,
                    const std::wstring& label)
{
    const float ratio = (std::max)(0.0f, (std::min)(1.0f, value / maximum));
    renderer.DrawSolidRect(x + 220, y, 0, 440, 19, 0.08f, 0.10f, 0.13f, 1);
    if (ratio > 0)
        renderer.DrawSolidRect(x + 220 * ratio, y, 0, 440 * ratio, 17, red, green, blue, 1);
    renderer.DrawText(x + 8,
                      y - 6,
                      label + L" " + std::to_wstring(int((std::max)(0.0f, value))) + L"/" +
                          std::to_wstring(int(maximum)));
}
} // namespace PlayerState
