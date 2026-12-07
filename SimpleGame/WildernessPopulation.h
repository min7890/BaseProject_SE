#pragma once

#include "TutorialActors.h"
#include "WorldMonitor.h"
#include "WorldLayout.h"
#include <random>
#include <unordered_set>

struct RoamingMonster : Monster
{
    explicit RoamingMonster(Vec2 position) : Monster(position, 70, true), home(position)
    {
    }

    Vec2 home;
    Vec2 target;
    float respawn = 0;
    float thinkTime = 0;
    float attackCooldown = 0;
    int maxHealth = 70;
    bool threateningResident = false;
    bool chasing = false;
};

class WildernessPopulation
{
  public:
    WildernessPopulation(SceneGraph& scene, Actor& player);
    void Configure(std::function<bool(Vec2)> walkable,
                   std::function<bool(Vec2)> visible,
                   std::function<void(const Monster&)> draw,
                   std::function<void(int, Vec2)> damagePlayer,
                   std::function<bool()> playerPresent,
                   ActorCollection<Npc>& residents);
    ActorCollection<RoamingMonster>& Monsters() { return m_Monsters; }
    void Reset();
    void UpdateBackground(float dt);
    void Attack(Vec2 origin,
                Vec2 facing,
                int damage,
                float previous,
                float remaining,
                std::unordered_set<Actor::Id>& hits);
    void Capture(MonitorScene& scene) const;

  private:
    bool FindSpawn(Vec2 oldPosition, Vec2& result, bool relocating);
    void Update(RoamingMonster& monster, float dt);
    bool InSafeVillage(Vec2 position) const;
    SceneGraph& m_Scene;
    Actor& m_Player;
    ActorCollection<Npc>* m_Residents = nullptr;
    ActorCollection<RoamingMonster> m_Monsters;
    std::function<bool(Vec2)> m_Walkable;
    std::function<bool(Vec2)> m_Visible;
    std::function<void(const Monster&)> m_Draw;
    std::function<void(int, Vec2)> m_DamagePlayer;
    std::function<bool()> m_PlayerPresent;
    std::mt19937 m_Random{70321};
    int m_Respawns = 0;
    int m_Kills = 0;
};
