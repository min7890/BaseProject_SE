#pragma once
#include "ActorCollection.h"

struct NpcWander
{
    Vec2 home;
    Vec2 target;
    float timer;
    float phase;
    bool moving;
};

struct Npc : Actor
{
    Npc(Vec2 position,
        float red,
        float green,
        float blue,
        std::wstring displayName,
        std::wstring dialogue,
        float offset)
        : Actor(position), r(red), g(green), b(blue), displayName(std::move(displayName)),
          line(std::move(dialogue)), animationOffset(offset)
    {
    }

    float r, g, b;
    std::wstring displayName;
    std::wstring line;
    float animationOffset;
    NpcWander wander = {};
};

struct Monster : Actor
{
    Monster(Vec2 position, int hp, bool living) : Actor(position), health(hp), alive(living)
    {
    }

    int health;
    bool alive;
};

struct Animal : Actor
{
    enum Kind
    {
        DEER,
        BOAR,
        WOLF
    };

    Animal(Kind type,
           Vec2 position,
           Vec2 origin,
           Vec2 heading,
           float timer,
           float offset,
           int hp,
           bool living)
        : Actor(position), kind(type), home(origin), direction(heading), changeTimer(timer),
          animationOffset(offset), health(hp), alive(living)
    {
    }

    Kind kind;
    Vec2 home;
    Vec2 direction;
    float changeTimer;
    float animationOffset;
    int health;
    bool alive;
};
