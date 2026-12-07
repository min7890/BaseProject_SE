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

    Vec2 intrusionSite;
    float reportTime = 0;
    float witnessCooldown = 0;
    int reportVillage = -1;
    Actor::Id defenseTarget = 0;
    float combatCooldown = 0;
    float modelDirection = 0;
    float r, g, b;
    std::wstring displayName;
    std::wstring line;
    float animationOffset;
    NpcWander wander = {};
    Vec2 workplace;
    int health = 3;
    float panicTime = 0.0f;
    int village = 0;
    int occupation = 0;
    // 0: sociable, 1: cautious, 2: diligent, 3: mercantile.
    int personality = 0;
    int maxHealth = 3;
    int attackPower = 1;
    int defense = 0;
    int coins = 0;
    int cargo = 0;
    int destinationVillage = 0;
    float actionTime = 0.0f;
    float routeRetry = 0.0f;
    float stalledTime = 0.0f;
    float workTime = 0.0f;
    float mealTime = 0.0f;
    std::wstring activity;
    bool meeting = false;
    std::vector<int> knownRumors;
    // Village where each rumor was learned; used to prove a physical delivery.
    std::vector<int> rumorLearnedAt;
    std::vector<Vec2> route;
    size_t routeIndex = 0;
};

struct Monster : Actor
{
    Monster(Vec2 position, int hp, bool living) : Actor(position), health(hp), alive(living)
    {
    }

    int health;
    bool alive;
    float modelDirection = 0;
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
