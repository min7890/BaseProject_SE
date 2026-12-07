#include "stdafx.h"
#include "WildernessPopulation.h"
#include "PlayerState.h"
#include "SwordCombat.h"
#include "Profiler.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace
{
float Distance(Vec2 a, Vec2 b)
{
    const float x = a.x - b.x, y = a.y - b.y;
    return std::sqrt(x * x + y * y);
}
} // namespace

WildernessPopulation::WildernessPopulation(SceneGraph& scene, Actor& player)
    : m_Scene(scene), m_Player(player), m_Monsters(scene, "WildernessMonsters")
{
}

void WildernessPopulation::Configure(std::function<bool(Vec2)> walkable,
                                     std::function<bool(Vec2)> visible,
                                     std::function<void(const Monster&)> draw,
                                     std::function<void(int, Vec2)> damagePlayer,
                                     std::function<bool()> playerPresent,
                                     ActorCollection<Npc>& residents)
{
    m_Walkable = std::move(walkable);
    m_Visible = std::move(visible);
    m_Draw = std::move(draw);
    m_DamagePlayer = std::move(damagePlayer);
    m_PlayerPresent = std::move(playerPresent);
    m_Residents = &residents;
}

bool WildernessPopulation::InSafeVillage(Vec2 point) const
{
    for (int v = 0; v < WorldLayout::VillageCount; ++v)
        if (Distance(point, WorldLayout::Center(v)) < 12)
            return true;
    return false;
}

bool WildernessPopulation::FindSpawn(Vec2 oldPosition, Vec2& result, bool relocating)
{
    std::uniform_real_distribution<float> progress(0.28f, 0.72f), offset(-8, 8);
    for (int attempt = 0; attempt < 240; ++attempt)
    {
        const int corridor = int(m_Random() % WorldLayout::VillageCount);
        const Vec2 a = WorldLayout::Center(corridor);
        const Vec2 b = WorldLayout::Center((corridor + 1) % WorldLayout::VillageCount);
        const float t = progress(m_Random), side = offset(m_Random);
        const float length = Distance(a, b);
        const Vec2 candidate(a.x + (b.x - a.x) * t - (b.y - a.y) / length * side,
                             a.y + (b.y - a.y) * t + (b.x - a.x) / length * side);
        if (!m_Walkable(candidate) || InSafeVillage(candidate) ||
            (relocating && Distance(candidate, oldPosition) < 10) ||
            (m_PlayerPresent() && Distance(candidate, m_Player.GetWorldPosition()) < 10))
            continue;
        bool clear = true;
        for (int sideIndex = 0; sideIndex < 8; ++sideIndex)
        {
            const float angle = sideIndex * 6.2831853f / 8;
            if (!m_Walkable(Vec2(candidate.x + std::cos(angle) * 0.5f,
                                 candidate.y + std::sin(angle) * 0.5f)))
                clear = false;
        }
        for (const RoamingMonster& other : m_Monsters)
            if (other.alive && Distance(candidate, other.GetWorldPosition()) < 1.0f)
                clear = false;
        if (clear)
        {
            result = candidate;
            return true;
        }
    }
    Profiler::Get().Count("wilderness.spawn_retry_exhausted");
    return false;
}

void WildernessPopulation::Reset()
{
    PROFILE_SCOPE("wilderness.reset");
    m_Monsters.clear();
    m_Random.seed(70321);
    m_Kills = m_Respawns = 0;
    for (int i = 0; i < WorldLayout::RoamingMonsterCount; ++i)
    {
        Vec2 spawn;
        if (!FindSpawn(Vec2(), spawn, false))
            throw std::runtime_error("Could not populate wilderness safely");
        RoamingMonster& monster = m_Monsters.Emplace(spawn);
        monster.maxHealth = 55 + (i % 3) * 15;
        monster.health = monster.maxHealth;
        monster.target = spawn;
        monster.thinkTime = float(i % 10) * 0.2f;
        monster.name = "WildernessMonster";
        monster.canOccupy = m_Walkable;
        monster.visibility = [&monster]()
        {
            return monster.alive;
        };
        monster.culling = [this, &monster]()
        {
            return m_Visible(monster.GetWorldPosition());
        };
        monster.onRender = [this](const Actor& actor, Renderer&)
        {
            m_Draw(static_cast<const Monster&>(actor));
        };
        monster.onUpdate = [this](Actor& actor, float dt)
        {
            Update(static_cast<RoamingMonster&>(actor), dt);
        };
    }
    Profiler::Get().Gauge("wilderness.registered", static_cast<double>(m_Monsters.size()));
    Profiler::Get().Gauge("wilderness.kills", 0);
    Profiler::Get().Gauge("wilderness.respawns", 0);
}

void WildernessPopulation::Update(RoamingMonster& monster, float dt)
{
    ProfileScope detail("wilderness.actor_update", Profiler::Get().Detailed());
    if (!monster.alive)
    {
        monster.respawn -= dt;
        if (monster.respawn > 0)
            return;
        Vec2 spawn;
        if (!FindSpawn(monster.GetWorldPosition(), spawn, true))
        {
            monster.respawn = 0.25f;
            return;
        }
        monster.SetWorldPosition(spawn);
        monster.home = monster.target = spawn;
        monster.health = monster.maxHealth;
        monster.alive = true;
        monster.chasing = false;
        monster.threateningResident = false;
        monster.attackCooldown = 0;
        monster.ResetHitReaction();
        ++m_Respawns;
        Profiler::Get().Gauge("wilderness.respawns", m_Respawns);
        return;
    }
    monster.attackCooldown = (std::max)(0.0f, monster.attackCooldown - dt);
    if (monster.IsKnockedBack())
        return;
    const Vec2 position = monster.GetWorldPosition();
    const Vec2 player = m_Player.GetWorldPosition();
    Npc* victim = nullptr;
    bool targetPlayer = false;
    Vec2 target = player;
    float nearest = 8.0f;
    if (Distance(position, monster.home) < 14)
    {
        if (m_PlayerPresent() && !InSafeVillage(player) && Distance(position, player) < nearest)
        {
            nearest = Distance(position, player);
            targetPlayer = true;
        }
        if (m_Residents)
            for (size_t i = 0; i < m_Residents->size(); ++i)
            {
                Npc& npc = (*m_Residents)[i];
                const Vec2 point = npc.GetWorldPosition();
                const float distance = Distance(position, point);
                if (!npc.IsActive() || npc.health <= 0 || InSafeVillage(point) || distance >= nearest)
                    continue;
                nearest = distance;
                victim = &npc;
                target = point;
                targetPlayer = false;
            }
    }
    monster.threateningResident = victim != nullptr;
    if (victim && Distance(position, victim->GetWorldPosition()) < 1.8f &&
        victim->combatCooldown <= 0 && !victim->IsKnockedBack() &&
        SwordCombat::ClearLine(position, victim->GetWorldPosition(), m_Walkable))
    {
        victim->combatCooldown = 0.9f;
        victim->activity = L"야생 짐승과 교전";
        monster.health -= (std::max)(1, victim->attackPower);
        monster.BeginHitReaction(victim->GetWorldPosition());
        if (monster.health <= 0)
        {
            monster.health = 0;
            monster.alive = false;
            monster.respawn = 2.0f;
            ++m_Kills;
            ++victim->cargo;
            victim->coins += 3;
            Profiler::Get().Count("society.npc_hunt_kills");
        }
        return;
    }

    monster.chasing = targetPlayer || victim != nullptr;
    monster.thinkTime -= dt;
    if (monster.chasing)
        monster.target = target;
    else if (monster.thinkTime <= 0 || Distance(position, monster.target) < 0.3f)
    {
        const float angle = float(m_Random() % 6283) * 0.001f;
        monster.target =
            Vec2(monster.home.x + std::cos(angle) * 3, monster.home.y + std::sin(angle) * 3);
        monster.thinkTime = 1.5f;
    }
    const float distance = Distance(position, monster.target);
    monster.modelDirection =
        ModelDirection(Vec2(monster.target.x - position.x, monster.target.y - position.y),
                       monster.modelDirection,
                       dt);
    if (distance > 0.01f)
    {
        const float step = (std::min)(distance, dt * (monster.chasing ? 1.7f : 0.85f));
        Vec2 next(position.x + (monster.target.x - position.x) * step / distance, position.y);
        if (m_Walkable(next) && !InSafeVillage(next))
            monster.SetWorldPosition(next);
        next = monster.GetWorldPosition();
        next.y += (monster.target.y - position.y) * step / distance;
        if (m_Walkable(next) && !InSafeVillage(next))
            monster.SetWorldPosition(next);
        if (Distance(position, monster.GetWorldPosition()) < step * 0.1f)
            monster.thinkTime = 0;
    }
    const Vec2 source = monster.GetWorldPosition();
    if (monster.chasing && monster.attackCooldown <= 0 && Distance(source, target) < 0.8f &&
        SwordCombat::ClearLine(source, target, m_Walkable))
    {
        monster.attackCooldown = 0.7f;
        if (targetPlayer)
            m_DamagePlayer(16, source);
        else if (victim)
        {
            victim->health = (std::max)(0, victim->health - (std::max)(1, 16 - victim->defense));
            if (victim->occupation == 7 || victim->occupation == 0)
            {
                victim->panicTime = 0;
                victim->intrusionSite = source;
                victim->reportVillage = victim->village;
                victim->reportTime = 45;
            }
            else
                victim->panicTime = victim->personality == 1 ? 18.0f : 12.0f;
            victim->BeginHitReaction(source);
            if (victim->health == 0)
            {
                victim->wander.moving = false;
                victim->ResetHitReaction();
                victim->SetActive(false);
                victim->SetVisible(false);
            }
        }
    }
}

void WildernessPopulation::Attack(Vec2 origin,
                                  Vec2 facing,
                                  int damage,
                                  float previous,
                                  float remaining,
                                  std::unordered_set<Actor::Id>& hits)
{
    PROFILE_SCOPE("wilderness.UpdateSwordSwing");
    for (size_t i = 0; i < m_Monsters.size(); ++i)
    {
        RoamingMonster& monster = m_Monsters[i];
        if (!monster.alive || hits.find(monster.GetId()) != hits.end())
            continue;
        const Vec2 position = monster.GetWorldPosition();
        if (!SwordCombat::Hits(origin, facing, position, previous, remaining) ||
            !SwordCombat::ClearLine(origin, position, m_Walkable))
            continue;
        hits.insert(monster.GetId());
        monster.health = (std::max)(0, monster.health - damage);
        monster.BeginHitReaction(origin);
        if (monster.health == 0)
        {
            monster.alive = false;
            monster.chasing = false;
            monster.respawn = 1.5f + float(m_Random() % 1500) / 1000;
            monster.ResetHitReaction();
            ++m_Kills;
            if (PlayerState::Get().stats.GainExperience(16) > 0)
                PlayerState::Get().health = PlayerState::Get().stats.maxHealth;
            Profiler::Get().Gauge("wilderness.kills", m_Kills);
        }
    }
}

void WildernessPopulation::UpdateBackground(float dt)
{
    m_Scene.UpdateSubtree(m_Monsters.GroupId(), dt);
}

void WildernessPopulation::Capture(MonitorScene& scene) const
{
    int alive = 0;
    for (const RoamingMonster& monster : m_Monsters)
    {
        if (monster.alive)
            ++alive;
        MonitorEntity entity = DescribeMonitorActor(monster,
                                                    scene.id,
                                                    L"길목의 안개 짐승",
                                                    "monster",
                                                    !monster.alive ? L"다른 위치 재생성 대기"
                                                    : monster.IsKnockedBack() ? L"피격·넉백"
                                                    : monster.chasing         ? L"추격"
                                                                              : L"배회");
        entity.health = monster.health;
        entity.maxHealth = monster.maxHealth;
        entity.alive = entity.present = monster.alive;
        entity.role = L"마을 사이 몬스터";
        scene.entities.push_back(entity);
    }
    Profiler::Get().Gauge("wilderness.alive", alive);
}
