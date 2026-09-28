#pragma once

#include "Actor.h"
#include <array>
#include <random>
#include <vector>

namespace LevelWorld
{
constexpr int Size = 41;
constexpr int Center = Size / 2;

enum class Tile
{
    Ground,
    Tree,
    Water,
    Rock
};

using Point = Vec2;

class Map
{
  public:
    void Generate(unsigned int seed);
    bool Walkable(Point point) const;
    Tile At(int x, int y) const;
    int Index(Point point) const;
    Point Position(int index) const;
    std::vector<int> Distances(Point target) const;

    const std::vector<int>& OpenCells() const
    {
        return m_Open;
    }

    unsigned int Seed() const
    {
        return m_Seed;
    }

  private:
    std::array<Tile, Size * Size> m_Tiles;
    std::vector<int> m_Open;
    unsigned int m_Seed = 0;
};

struct Stats
{
    int level = 1;
    int experience = 0;
    int maxHealth = 100;
    int attack = 14;
    int defense = 2;

    int RequiredExperience() const
    {
        return 40 + (level - 1) * 25;
    }

    void Recalculate();
    int GainExperience(int amount);
};
} // namespace LevelWorld
