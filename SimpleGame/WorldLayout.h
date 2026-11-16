#pragma once

#include "Actor.h"
#include <cstddef>

namespace WorldLayout
{
constexpr int VillageCount = 5;
constexpr int PopulationPerVillage = 20;
constexpr int ResidentCount = VillageCount * PopulationPerVillage - 2;
constexpr int RoamingMonsterCount = 100;
constexpr int MinX = -46, MaxX = 86, MinY = -18, MaxY = 110;
constexpr int Width = MaxX - MinX + 1, Height = MaxY - MinY + 1;
constexpr float PlayerSpeed = 3.0f;
constexpr float VillageRadius = 17.0f;

inline Vec2 Center(int village)
{
    const Vec2 centers[] = {{-10, 0}, {50, 0}, {68.5f, 57}, {20, 92.3f}, {-28.5f, 57}};
    return centers[village];
}

inline int ResidentVillage(std::size_t index)
{
    return index < 18 ? 0 : 1 + int(index - 18) / PopulationPerVillage;
}

inline int ResidentSlot(std::size_t index)
{
    return index < 18 ? int(index) : int(index - 18) % PopulationPerVillage;
}

inline Vec2 Home(std::size_t index)
{
    const Vec2 center = Center(ResidentVillage(index));
    const int slot = ResidentSlot(index);
    const int porch = slot / 5;
    const int side = porch % 2 ? 1 : -1;
    const int row = porch / 2 ? 1 : -1;
    return Vec2(center.x + side * 6.0f + (slot % 5 - 2) * 1.0f, center.y + row * 3.2f);
}
} // namespace WorldLayout
