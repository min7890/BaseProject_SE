#pragma once
#include "Actor.h"

namespace LevelOne
{
class EnemyActor : public Actor
{
  public:
    EnemyActor(Vec2 position, int species)
        : Actor(position), waypoint(position), kind(species), health(species ? 55 : 32),
          strike(position), patrol(position)
    {
    }

    Vec2 waypoint;
    float modelDirection = 0;
    int kind;
    int health;
    float cooldown = 1;
    float windup = 0;
    float respawn = 0;
    Vec2 strike;
    Vec2 patrol;
    bool hitBySwing = false;
    bool chasing = false;
    float blockedTime = 0;
};

class DropActor : public Actor
{
  public:
    DropActor(Vec2 position, int itemKind) : Actor(position), kind(itemKind)
    {
    }

    int kind;
};
} // namespace LevelOne
