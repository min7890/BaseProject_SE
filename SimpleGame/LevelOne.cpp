#include "stdafx.h"
#include <Windows.h>
#include "LevelOne.h"
#include "LevelWorld.h"
#include "ModelCache.h"
#include "Renderer.h"
#include "Profiler.h"
#include "WorldMonitor.h"
#include "ActorCollection.h"
#include "LevelActors.h"
#include "PlayerState.h"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cwctype>
#include <map>
#include <random>
#include <string>

namespace
{
using LevelWorld::Point;
using LevelWorld::Tile;

Point MakePoint(float x, float y)
{
    Point p;
    p.x = x;
    p.y = y;
    return p;
}

float Distance(Point a, Point b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}

Point Direction(Point from, Point to)
{
    float distance = Distance(from, to);
    return distance > 0.001f ? MakePoint((to.x - from.x) / distance, (to.y - from.y) / distance)
                             : Point{};
}

using Enemy = LevelOne::EnemyActor;
using Drop = LevelOne::DropActor;

SceneGraph g_Scene;
Actor& g_PlayerActor = g_Scene.Create<Actor>(g_Scene.Root());
ActorCollection<Enemy> g_Enemies(g_Scene, "LevelOneEnemies");
ActorCollection<Drop> g_Drops(g_Scene, "LevelOneDrops");
ActorCollection<Actor> g_MapActors(g_Scene, "LevelOneEnvironment");

void ConfigureEnemy(Enemy& enemy);
void ConfigureDrop(Drop& drop);
void BuildMapActors();
void ConfigurePlayerAndHUD();
Renderer* g_Renderer = nullptr;
LevelWorld::Map g_Map;
LevelWorld::Stats& g_Stats = PlayerState::Get().stats;
ModelCache g_Models;
std::mt19937 g_Random;

Point g_Facing;
const Point kCamp = MakePoint(LevelWorld::Center, LevelWorld::Center);
bool g_Keys[256] = {};
int g_Width = 1000, g_Height = 700;
int& g_Health = PlayerState::Get().health;
int& g_WeaponBonus = PlayerState::Get().weaponBonus;
int g_Coins = 0, g_Potions = 3, g_Materials = 0;
int g_Kills = 0;
float g_Time = 0, g_Attack = 0, g_Invulnerable = 0, g_Dodge = 0, g_DodgeCooldown = 0;
float g_MessageTime = 0, g_WalkPhase = 0;
constexpr float kMaxMana = PlayerState::MaxMana, kManaCost = PlayerState::AttackManaCost,
                kSwingDuration = 0.5f, kReach = 2.8f;
float& g_Mana = PlayerState::Get().mana;
float& g_ManaDelay = PlayerState::Get().manaDelay;
Point g_AttackFacing;
std::wstring g_Message;
bool g_Inventory = false;

void Message(const std::wstring& text)
{
    g_Message = text;
    g_MessageTime = 4.5f;
}

Point Project(Point p)
{
    return MakePoint(
        (p.x - p.y - g_PlayerActor.GetWorldPosition().x + g_PlayerActor.GetWorldPosition().y) *
            28.0f,
        -(p.x + p.y - g_PlayerActor.GetWorldPosition().x - g_PlayerActor.GetWorldPosition().y) *
                15.0f -
            45.0f);
}

bool Visible(Point p)
{
    return std::fabs(p.x) < g_Width * 0.5f + 100 && std::fabs(p.y) < g_Height * 0.5f + 160;
}

void Text(float x, float y, const std::wstring& value)
{
    g_Renderer->DrawText(x, y, value);
}

void Panel(float x, float y, float w, float h)
{
    g_Renderer->DrawSolidRect(x, y, 0, w, h, 0.025f, 0.04f, 0.055f, 0.94f);
}

bool ClearLine(Point from, Point to)
{
    Profiler::Get().Count("collision_line_tests");
    int steps = static_cast<int>(Distance(from, to) * 10) + 1;
    for (int i = 1; i <= steps; ++i)
    {
        float t = static_cast<float>(i) / steps;
        if (!g_Map.Walkable(MakePoint(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t)))
            return false;
    }
    return true;
}

Point SpawnPoint()
{
    const auto& cells = g_Map.OpenCells();
    for (int attempt = 0; attempt < 200; ++attempt)
    {
        Point p = g_Map.Position(cells[g_Random() % cells.size()]);
        bool free = Distance(p, kCamp) > 5 && Distance(p, g_PlayerActor.GetWorldPosition()) > 4;
        for (const Enemy& e : g_Enemies)
            if (e.health > 0 && Distance(p, e.GetWorldPosition()) < 1.1f)
                free = false;
        if (free)
            return p;
    }
    // All cells are reachable; choose the farthest as a bounded fallback.
    Point best = kCamp;
    float farthest = 0;
    for (int cell : cells)
    {
        Point p = g_Map.Position(cell);
        float d = Distance(p, g_PlayerActor.GetWorldPosition());
        if (d > farthest)
        {
            farthest = d;
            best = p;
        }
    }
    return best;
}

void NewMap()
{
    PROFILE_SCOPE("level1.NewMap");
    g_PlayerActor.SetWorldPosition(kCamp);
    g_PlayerActor.ResetHitReaction();
    g_Facing = MakePoint(0.707f, 0.707f);
    g_Map.Generate(g_Random());
    Profiler::Get().Gauge("map_seed", g_Map.Seed());
    g_Enemies.clear();
    g_Drops.clear();
    BuildMapActors();
    for (int i = 0; i < 24; ++i)
    {
        Point spawn = SpawnPoint();
        Enemy& enemy = g_Enemies.Emplace(spawn, i % 2);
        enemy.patrol = SpawnPoint();
        ConfigureEnemy(enemy);
    }

    g_Health = g_Stats.maxHealth;
    g_Attack = g_Dodge = g_DodgeCooldown = 0;
    g_Invulnerable = 2;
    g_Mana = kMaxMana;
    g_ManaDelay = 0;
    Message(L"새 사냥터 생성 완료. 야영지는 안전합니다. 몬스터를 사냥해 성장하세요.");
}

void AwardKill(Enemy& enemy)
{
    ++g_Kills;
    int gained = enemy.kind ? 25 : 16;
    int oldHealth = g_Stats.maxHealth;
    int oldAttack = g_Stats.attack;
    int oldDefense = g_Stats.defense;
    int levels = g_Stats.GainExperience(gained);
    if (levels > 0)
    {
        g_Health = g_Stats.maxHealth;
        Message(L"레벨업! 체력 " + std::to_wstring(oldHealth) + L" → " +
                std::to_wstring(g_Stats.maxHealth) + L" / 공격 " + std::to_wstring(oldAttack) +
                L" → " + std::to_wstring(g_Stats.attack) + L" / 방어 " +
                std::to_wstring(oldDefense) + L" → " + std::to_wstring(g_Stats.defense));
    }
    else
        Message(L"경험치 +" + std::to_wstring(gained) + L"  [E]로 전리품을 획득하세요.");

    int roll = g_Random() % 10;
    int kind = roll < 4 ? 0 : (roll < 7 ? 1 : (roll < 9 ? 2 : 3));
    // Prevent indefinite rendering growth during long grinding sessions.
    if (g_Drops.size() >= 128)
        g_Drops.Remove(0);
    ConfigureDrop(g_Drops.Emplace(enemy.GetWorldPosition(), kind));
    enemy.respawn = 12;
    enemy.windup = 0;
}

void Attack()
{
    if (!g_PlayerActor.IsActive() || g_PlayerActor.IsKnockedBack() || g_Attack > 0 || g_Inventory ||
        g_Mana < kManaCost)
        return;
    g_Mana -= kManaCost;
    g_ManaDelay = PlayerState::ManaRecoveryDelay;
    g_Attack = kSwingDuration;
    g_AttackFacing = g_Facing;
    for (size_t i = 0; i < g_Enemies.size(); ++i)
        g_Enemies[i].hitBySwing = false;
}

void UpdateSwing(float previous)
{
    PROFILE_SCOPE("level1.UpdateSwing");
    if (previous <= 0)
        return;
    float start = -1.35f + (1 - previous / kSwingDuration) * 2.7f;
    float end = -1.35f + (1 - (std::max)(0.0f, g_Attack) / kSwingDuration) * 2.7f;
    for (size_t i = 0; i < g_Enemies.size(); ++i)
    {
        Enemy& enemy = g_Enemies[i];
        if (!enemy.IsActive() || enemy.health <= 0 || enemy.hitBySwing)
            continue;
        Point direction = Direction(g_PlayerActor.GetWorldPosition(), enemy.GetWorldPosition());
        float angle = std::atan2(g_AttackFacing.x * direction.y - g_AttackFacing.y * direction.x,
                                 g_AttackFacing.x * direction.x + g_AttackFacing.y * direction.y);
        if (Distance(g_PlayerActor.GetWorldPosition(), enemy.GetWorldPosition()) <= kReach &&
            angle >= start - 0.22f && angle <= end + 0.22f &&
            ClearLine(g_PlayerActor.GetWorldPosition(), enemy.GetWorldPosition()))
        {
            enemy.hitBySwing = true;
            enemy.health -= g_Stats.attack + g_WeaponBonus;
            enemy.BeginHitReaction(g_PlayerActor.GetWorldPosition());
            enemy.windup = 0;
            enemy.cooldown = (std::max)(enemy.cooldown, 0.35f);
            enemy.waypoint = enemy.GetWorldPosition();
            if (enemy.health <= 0)
            {
                enemy.ResetHitReaction();
                AwardKill(enemy);
            }
        }
    }
}

void Interact()
{
    for (size_t i = 0; i < g_Drops.size(); ++i)
    {
        Drop& drop = g_Drops[i];
        if (!drop.IsActive() ||
            Distance(g_PlayerActor.GetWorldPosition(), drop.GetWorldPosition()) > 1.25f)
            continue;
        if (drop.kind == 0)
        {
            g_Coins += 5;
            Message(L"금화 5개를 획득했습니다.");
        }
        else if (drop.kind == 1)
        {
            ++g_Potions;
            Message(L"회복 물약 획득. [Q]로 사용할 수 있습니다.");
        }
        else if (drop.kind == 2)
        {
            ++g_Materials;
            Message(L"마력 파편을 획득했습니다.");
        }
        else if (g_WeaponBonus == 0)
        {
            g_WeaponBonus = 4;
            Message(L"사냥꾼의 검 자동 장착! 공격력 +4.");
        }
        else
        {
            g_Coins += 12;
            Message(L"중복 장비를 금화 12개로 교환했습니다.");
        }
        g_Drops.Remove(i);
        return;
    }
    if (Distance(g_PlayerActor.GetWorldPosition(), kCamp) < 2.5f)
    {
        g_Health = g_Stats.maxHealth;
        g_Mana = kMaxMana;
        if (g_Potions < 3)
            g_Potions = 3;
        Message(L"야영지에서 회복했습니다. 물약도 최소 3개로 보충합니다.");
    }
}

void MovePlayer(Point direction, float distance)
{
    PROFILE_SCOPE("level1.MovePlayer");
    // Substeps keep a dodge from tunnelling across rocks or water.
    int count = static_cast<int>(distance / 0.08f) + 1;
    for (int i = 0; i < count; ++i)
    {
        Point x = MakePoint(g_PlayerActor.GetWorldPosition().x + direction.x * distance / count,
                            g_PlayerActor.GetWorldPosition().y);
        if (g_Map.Walkable(x))
            g_PlayerActor.SetWorldPosition(x);
        Point y = MakePoint(g_PlayerActor.GetWorldPosition().x,
                            g_PlayerActor.GetWorldPosition().y + direction.y * distance / count);
        if (g_Map.Walkable(y))
            g_PlayerActor.SetWorldPosition(y);
    }
}

void UpdateEnemy(Enemy& enemy, float dt)
{
    PROFILE_SCOPE("level1.UpdateEnemy");
    if (enemy.health <= 0)
    {
        enemy.respawn -= dt;
        if (enemy.respawn <= 0)
        {
            enemy.SetWorldPosition(SpawnPoint());
            enemy.ResetHitReaction();
            enemy.waypoint = enemy.GetWorldPosition();
            enemy.health = enemy.kind ? 55 : 32;
            enemy.cooldown = 1;
            enemy.patrol = SpawnPoint();
            enemy.hitBySwing = true;
            enemy.blockedTime = 0;
            enemy.chasing = false;
        }
        return;
    }

    enemy.cooldown -= dt;
    if (enemy.IsKnockedBack())
    {
        enemy.waypoint = enemy.GetWorldPosition();
        return;
    }
    if (enemy.windup > 0)
    {
        enemy.windup -= dt;
        if (enemy.windup <= 0)
        {
            enemy.cooldown = 1.3f;
            if (Distance(g_PlayerActor.GetWorldPosition(), kCamp) > 3 &&
                Distance(g_PlayerActor.GetWorldPosition(), enemy.strike) < 1 &&
                g_Invulnerable <= 0 &&
                ClearLine(enemy.GetWorldPosition(), g_PlayerActor.GetWorldPosition()))
            {
                int damage = (std::max)(1, (enemy.kind ? 18 : 12) - g_Stats.defense);
                g_Health -= damage;
                g_Invulnerable = 0.7f;
                g_PlayerActor.BeginHitReaction(enemy.GetWorldPosition());
                g_Attack = g_Dodge = 0;
            }
        }
        return;
    }

    float playerDistance = Distance(enemy.GetWorldPosition(), g_PlayerActor.GetWorldPosition());
    bool playerOutsideCamp =
        g_PlayerActor.IsActive() && Distance(g_PlayerActor.GetWorldPosition(), kCamp) > 3;
    // Hysteresis avoids rapidly switching between pursuit and patrol at the detection boundary.
    enemy.chasing = playerOutsideCamp && playerDistance < (enemy.chasing ? 16.0f : 12.0f);
    if (enemy.chasing && playerDistance < 1.1f && enemy.cooldown <= 0 &&
        ClearLine(enemy.GetWorldPosition(), g_PlayerActor.GetWorldPosition()))
    {
        enemy.windup = 0.65f;
        enemy.strike = g_PlayerActor.GetWorldPosition();
        return;
    }

    Point goal = enemy.chasing ? g_PlayerActor.GetWorldPosition() : enemy.patrol;
    // During attack recovery, circle nearby instead of standing at the player's exact position.
    if (enemy.chasing && playerDistance < 1.0f && enemy.cooldown > 0)
    {
        Point away = Direction(g_PlayerActor.GetWorldPosition(), enemy.GetWorldPosition());
        if (std::fabs(away.x) + std::fabs(away.y) < 0.01f)
            away = MakePoint(1, 0);
        Point orbit(g_PlayerActor.GetWorldPosition().x - away.y * 1.3f,
                    g_PlayerActor.GetWorldPosition().y + away.x * 1.3f);
        if (g_Map.Walkable(orbit))
            goal = orbit;
    }
    if (!enemy.chasing && Distance(enemy.GetWorldPosition(), enemy.patrol) < 0.1f)
    {
        enemy.patrol = SpawnPoint();
        goal = enemy.patrol;
    }

    if (Distance(enemy.GetWorldPosition(), enemy.waypoint) < 0.001f)
    {
        enemy.SetWorldPosition(enemy.waypoint);
        int current = g_Map.Index(enemy.GetWorldPosition());
        auto paths = g_Map.Distances(goal);
        if (current >= 0 && paths[current] >= 0)
        {
            Point centre = g_Map.Position(current);
            // Re-centre after a moving, sub-tile target before entering a different grid cell.
            if (g_Map.Index(goal) != current && Distance(enemy.GetWorldPosition(), centre) > 0.001f)
                enemy.waypoint = centre;
            else if (g_Map.Index(goal) == current)
                enemy.waypoint = goal;
            else
            {
                int next = current;
                int x = current % LevelWorld::Size, y = current / LevelWorld::Size;
                const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
                for (int i = 0; i < 4; ++i)
                {
                    int nx = x + dx[i], ny = y + dy[i];
                    if (nx < 0 || ny < 0 || nx >= LevelWorld::Size || ny >= LevelWorld::Size)
                        continue;
                    int cell = ny * LevelWorld::Size + nx;
                    if (paths[cell] >= 0 && paths[cell] < paths[next])
                        next = cell;
                }
                enemy.waypoint = g_Map.Position(next);
            }
        }
        else
        {
            // A stale/invalid goal cannot permanently disable this actor's movement.
            enemy.patrol = SpawnPoint();
            enemy.chasing = false;
            if (current >= 0)
                enemy.waypoint = g_Map.Position(current);
        }
    }

    Point before = enemy.GetWorldPosition();
    float remaining = Distance(before, enemy.waypoint);
    float step = (std::min)((enemy.kind ? 1.6f : 1.0f) * dt, remaining);
    Point direction = Direction(before, enemy.waypoint);
    Point candidate(before.x + direction.x * step, before.y + direction.y * step);
    if (g_Map.Walkable(candidate) && ClearLine(before, candidate))
    {
        enemy.SetWorldPosition(step >= remaining ? enemy.waypoint : candidate);
        enemy.blockedTime = 0;
    }
    else
    {
        enemy.blockedTime += dt;
        int current = g_Map.Index(before);
        if (current >= 0)
            enemy.waypoint = g_Map.Position(current);
        if (enemy.blockedTime > 0.5f)
        {
            enemy.patrol = SpawnPoint();
            enemy.chasing = false;
            enemy.blockedTime = 0;
        }
    }
}

void DrawWeapon(Point position)
{
    float base = std::atan2(g_Attack > 0 ? g_AttackFacing.y : g_Facing.y,
                            g_Attack > 0 ? g_AttackFacing.x : g_Facing.x);
    float angle = base + (g_Attack > 0 ? -1.35f + (1 - g_Attack / kSwingDuration) * 2.7f : 0.6f);
    auto tip = [&](float a, float reach)
    {
        Point p =
            Project(MakePoint(position.x + std::cos(a) * reach, position.y + std::sin(a) * reach));
        p.y += 26;
        return p;
    };
    if (g_Attack > 0)
    {
        for (int i = 0; i < 8; ++i)
        {
            float a = (std::max)(base - 1.35f, angle - i * 0.07f);
            float b = (std::max)(base - 1.35f, a - 0.07f);
            Point p = tip(a, kReach), q = tip(b, kReach);
            Point u = tip(b, kReach * 0.65f), v = tip(a, kReach * 0.65f);
            float quad[] = {p.x, p.y, q.x, q.y, u.x, u.y, v.x, v.y};
            g_Renderer->DrawQuad(quad, 0.72f, 0.86f, 1.0f, 0.30f * (1 - i / 8.0f));
        }
    }
    Point grip = tip(angle, 0.35f);
    Point end = tip(angle, g_Attack > 0 ? kReach : 1.6f);
    Point axis = Direction(grip, end);
    Point side = MakePoint(-axis.y * 3, axis.x * 3);
    float blade[] = {grip.x + side.x,
                     grip.y + side.y,
                     end.x,
                     end.y,
                     end.x - side.x,
                     end.y - side.y,
                     grip.x - side.x,
                     grip.y - side.y};
    g_Renderer->DrawQuad(blade, 0.80f, 0.88f, 0.94f, 1);
    g_Renderer->DrawCircle(grip.x, grip.y, 0, 11, 8, 0.65f, 0.43f, 0.16f, 1);
}

void DrawCamp(Point position)
{
    Point fire = Project(position);
    g_Renderer->DrawCircle(fire.x, fire.y, 0, 62, 31, 0.12f, 0.10f, 0.09f, 1);
    for (int i = 0; i < 10; ++i)
    {
        float a = i * 6.283185f / 10;
        g_Models.Draw(*g_Renderer,
                      ModelCache::Rock,
                      fire.x + std::cos(a) * 27,
                      fire.y + std::sin(a) * 13,
                      0,
                      0.30f);
    }
    g_Renderer->DrawSolidRect(fire.x, fire.y + 5, 0, 31, 8, 0.30f, 0.15f, 0.06f, 1);
    g_Renderer->DrawEffect(fire.x, fire.y + 30, 48, 70, 1, g_Time);
    g_Renderer->SetLight(0, fire.x, fire.y + 20, 230);
}

void StatusBar(float x,
               float y,
               float value,
               float maximum,
               float red,
               float green,
               float blue,
               const std::wstring& label)
{
    PlayerState::DrawBar(*g_Renderer, x, y, value, maximum, red, green, blue, label);
}

void DrawHUD()
{
    PROFILE_SCOPE("level1.DrawHUD");
    Renderer& r = *g_Renderer;
    float left = -g_Width * 0.5f + 18, top = g_Height * 0.5f - 24;
    Panel(left + 245, top - 83, 505, 194);
    Text(left, top, L"첫 레벨: 안개 사냥터 / 목표: 캐릭터 레벨 5");
    Text(left,
         top - 27,
         L"레벨 " + std::to_wstring(g_Stats.level) + L"   체력 " + std::to_wstring(g_Health) +
             L"/" + std::to_wstring(g_Stats.maxHealth) + L"   경험치 " +
             std::to_wstring(g_Stats.experience) + L"/" +
             (g_Stats.level == 50 ? L"최대" : std::to_wstring(g_Stats.RequiredExperience())));
    StatusBar(
        left, top - 50, float(g_Health), float(g_Stats.maxHealth), 0.72f, 0.16f, 0.19f, L"체력");
    StatusBar(left, top - 76, g_Mana, kMaxMana, 0.16f, 0.37f, 0.80f, L"마력");
    Text(left,
         top - 107,
         L"공격 " + std::to_wstring(g_Stats.attack + g_WeaponBonus) + L"  방어 " +
             std::to_wstring(g_Stats.defense) + L"  처치 " + std::to_wstring(g_Kills));
    Text(left,
         top - 134,
         g_Stats.level >= 5 ? L"성장 목표 달성! 자유롭게 사냥을 계속할 수 있습니다."
                            : L"F·좌클릭 공격(MP 12) / E 줍기·회복 / Q 물약 / I 능력치");
    float xpRatio = g_Stats.level == 50
                        ? 1.0f
                        : static_cast<float>(g_Stats.experience) / g_Stats.RequiredExperience();
    r.DrawSolidRect(left + 225, top - 154, 0, 450, 5, 0.12f, 0.17f, 0.20f, 1);
    if (xpRatio > 0)
        r.DrawSolidRect(
            left + 450 * xpRatio * 0.5f, top - 154, 0, 450 * xpRatio, 5, 0.39f, 0.75f, 0.84f, 1);

    Text(left,
         -g_Height * 0.5f + 24,
         L"WASD 이동 / SPACE 회피 / R 새 맵(성장 유지) / F1 튜토리얼 / F2 첫 레벨");
    if (g_MessageTime > 0)
    {
        Panel(0, -g_Height * 0.5f + 74, g_Width - 24.0f, 48);
        Text(left, -g_Height * 0.5f + 69, g_Message);
    }
    if (g_Inventory)
    {
        Panel(0, 0, 560, 310);
        Text(-245, 118, L"능력치 및 소지품 [I 닫기] - 일시정지");
        Text(-245, 78, L"최대 체력 " + std::to_wstring(g_Stats.maxHealth) + L" / 레벨당 +15");
        Text(-245,
             43,
             L"공격력 " + std::to_wstring(g_Stats.attack) + L" + 장비 " +
                 std::to_wstring(g_WeaponBonus) + L" / 레벨당 +3");
        Text(-245, 8, L"방어력 " + std::to_wstring(g_Stats.defense) + L" / 레벨당 +1");
        Text(-245,
             -27,
             L"금화 " + std::to_wstring(g_Coins) + L" / 물약 " + std::to_wstring(g_Potions) +
                 L" / 파편 " + std::to_wstring(g_Materials));
        Text(-245, -62, L"맵 시드: " + std::to_wstring(g_Map.Seed()));
        Text(-245,
             -97,
             g_Models.LoadedFromDisk()
                 ? L"모델: 파일 캐시 로딩"
                 : (g_Models.SavedToDisk() ? L"모델: 최초 생성 및 파일 저장 완료"
                                           : L"모델: 캐시 저장 실패, 메모리 사용"));
        Text(-245, -132, L"성장은 현재 실행 동안 유지됩니다.");
    }
}

void ConfigureDrop(Drop& drop)
{
    drop.name = "Loot";
    drop.culling = [&drop]()
    {
        return Visible(Project(drop.GetWorldPosition()));
    };
    drop.onRender = [](const Actor& actor, Renderer& renderer)
    {
        Point p = Project(actor.GetWorldPosition());
        if (Visible(p))
            g_Models.Draw(renderer, ModelCache::Loot, p.x, p.y);
    };
}

void ConfigureEnemy(Enemy& enemy)
{
    enemy.canOccupy = [](Vec2 position)
    {
        return g_Map.Walkable(position);
    };
    enemy.name = enemy.kind ? "Wolf" : "Slime";
    enemy.culling = [&enemy]()
    {
        return Visible(Project(enemy.GetWorldPosition()));
    };
    enemy.onUpdate = [](Actor& actor, float dt)
    {
        UpdateEnemy(static_cast<Enemy&>(actor), dt);
    };
    enemy.visibility = [&enemy]()
    {
        return enemy.health > 0;
    };
    enemy.onRender = [](const Actor& actor, Renderer& renderer)
    {
        const Enemy& enemy = static_cast<const Enemy&>(actor);
        Point p = Project(actor.GetWorldPosition());
        if (Visible(p))
            g_Models.Draw(renderer,
                          enemy.kind ? ModelCache::Wolf : ModelCache::Slime,
                          p.x,
                          p.y,
                          enemy.IsKnockedBack() ? 0.0f : g_Time * 7);
    };
    Actor& bar = g_Scene.Create<Actor>(enemy);
    bar.name = "EnemyHealthBar";
    bar.SetLayer(ActorLayer::Overlay);
    bar.onRender = [&enemy](const Actor& actor, Renderer& renderer)
    {
        Point p = Project(actor.GetWorldPosition());
        if (!Visible(p))
            return;
        float ratio = float((std::max)(0, enemy.health)) / (enemy.kind ? 55 : 32);
        renderer.DrawSolidRect(p.x, p.y + 50, 0, 34, 4, 0.15f, 0.05f, 0.06f, 1);
        renderer.DrawSolidRect(
            p.x - 17 + 17 * ratio, p.y + 50, 0, 34 * ratio, 4, 0.8f, 0.22f, 0.15f, 1);
    };
    Actor& warning = g_Scene.Create<Actor>(enemy);
    warning.name = "AttackTelegraph";
    warning.SetLayer(ActorLayer::Ground);
    warning.SetDepthOffset(10000);
    warning.visibility = [&enemy]()
    {
        return enemy.health > 0 && enemy.windup > 0;
    };
    warning.onUpdate = [&enemy](Actor& actor, float)
    {
        actor.SetWorldPosition(enemy.strike);
    };
    warning.onRender = [](const Actor& actor, Renderer& renderer)
    {
        Point p = Project(actor.GetWorldPosition());
        renderer.DrawCircle(p.x, p.y, 0, 54, 28, 1, 0.18f, 0.05f, 0.45f);
    };
}

void BuildMapActors()
{
    PROFILE_SCOPE("level1.BuildMapActors");
    g_MapActors.clear();
    g_Renderer->ClearStaticBatches();
    constexpr int chunkSize = 8;
    std::map<int, Actor*> chunks;
    for (int cy = 0; cy < LevelWorld::Size; cy += chunkSize)
    {
        for (int cx = 0; cx < LevelWorld::Size; cx += chunkSize)
        {
            unsigned key = cy * LevelWorld::Size + cx;
            Actor& chunk = g_MapActors.Emplace(Point(float(cx), float(cy)));
            chunk.name = "TerrainChunk";
            chunk.SetLayer(ActorLayer::Ground);
            chunk.onRender = [key](const Actor& actor, Renderer& renderer)
            {
                Point p = Project(actor.GetWorldPosition());
                renderer.DrawStaticBatch(key, p.x, p.y, g_Time);
            };
            chunks[key] = &chunk;
            g_Renderer->BeginStaticCapture(key);
            for (int y = cy; y < (std::min)(cy + chunkSize, LevelWorld::Size); ++y)
            {
                for (int x = cx; x < (std::min)(cx + chunkSize, LevelWorld::Size); ++x)
                {
                    Point local(float((x - cx) - (y - cy)) * 28, -float((x - cx) + (y - cy)) * 15);
                    if (g_Map.At(x, y) == Tile::Water)
                        g_Renderer->DrawEffect(local.x, local.y, 57, 31, 0, g_Time);
                    else
                    {
                        bool road = Distance(Point(float(x), float(y)), kCamp) <= 5.5f ||
                                    x == LevelWorld::Center || y == LevelWorld::Center;
                        float shade = ((x * 7 + y * 3) % 5) * 0.012f;
                        g_Renderer->DrawDiamond(local.x,
                                                local.y,
                                                0,
                                                57,
                                                31,
                                                road ? 0.43f : 0.16f + shade,
                                                road ? 0.36f : 0.25f + shade,
                                                road ? 0.24f : 0.17f,
                                                1);
                        if (road)
                            g_Renderer->DrawDiamond(
                                local.x + 3, local.y, 0, 18, 9, 0.55f, 0.47f, 0.33f, 0.65f);
                    }
                }
            }
            g_Renderer->EndStaticCapture();
        }
    }
    for (int y = 0; y < LevelWorld::Size; ++y)
    {
        for (int x = 0; x < LevelWorld::Size; ++x)
        {
            Tile tile = g_Map.At(x, y);
            if (tile != Tile::Tree && tile != Tile::Rock)
                continue;
            int cx = (x / chunkSize) * chunkSize, cy = (y / chunkSize) * chunkSize;
            Actor& prop = g_Scene.Create<Actor>(*chunks[cy * LevelWorld::Size + cx],
                                                Point(float(x - cx), float(y - cy)));
            prop.culling = [&prop]()
            {
                return Visible(Project(prop.GetWorldPosition()));
            };
            prop.name = tile == Tile::Tree ? "Tree" : "Rock";
            unsigned variation = unsigned(x * 31 + y * 73) ^ g_Map.Seed();
            float scale = tile == Tile::Rock ? 0.55f + (variation % 61) * 0.01f : 1;
            prop.onRender = [tile, scale](const Actor& actor, Renderer& renderer)
            {
                Point p = Project(actor.GetWorldPosition());
                if (!Visible(p))
                    return;
                float opacity = 1;
                if (tile == Tile::Tree)
                {
                    Point player = Project(g_PlayerActor.GetWorldPosition());
                    float horizontal = std::fabs(p.x - player.x);
                    float vertical = std::fabs(p.y + 48 - (player.y + 30));
                    float overlap = (std::max)(
                        0.0f,
                        (std::min)(1.0f, (std::min)((68 - horizontal) / 20, (86 - vertical) / 25)));
                    opacity = 1 - overlap * 0.78f;
                }
                g_Models.Draw(renderer,
                              tile == Tile::Tree ? ModelCache::Tree : ModelCache::Rock,
                              p.x,
                              p.y,
                              0,
                              scale,
                              opacity);
            };
        }
    }

    Actor& camp = g_MapActors.Emplace(kCamp);
    camp.name = "Camp";
    Actor& fire = g_Scene.Create<Actor>(camp, Point(1, 0));
    fire.name = "Campfire";
    fire.onRender = [](const Actor& actor, Renderer&)
    {
        DrawCamp(actor.GetWorldPosition());
    };
    for (int i = 0; i < 3; ++i)
    {
        Actor& bed = g_Scene.Create<Actor>(camp, Point(-2 + i * 1.4f, -2));
        bed.name = "Bedroll";
        bed.SetLayer(ActorLayer::Ground);
        bed.SetDepthOffset(10000);
        bed.onRender = [](const Actor& actor, Renderer& renderer)
        {
            Point p = Project(actor.GetWorldPosition());
            renderer.DrawDiamond(p.x, p.y, 0, 53, 27, 0.28f, 0.24f, 0.15f, 1);
            renderer.DrawDiamond(p.x, p.y + 3, 0, 43, 21, 0.37f, 0.43f, 0.30f, 1);
        };
    }
    Actor& tent = g_Scene.Create<Actor>(camp, Point(-3, -1));
    tent.name = "CampTent";
    tent.onRender = [](const Actor& actor, Renderer& renderer)
    {
        Point p = Project(actor.GetWorldPosition());
        float roof[] = {p.x - 47, p.y, p.x - 6, p.y + 57, p.x + 38, p.y + 36, p.x + 55, p.y - 8};
        renderer.DrawQuad(roof, 0.40f, 0.34f, 0.23f, 1);
        float entrance[] = {
            p.x - 47, p.y, p.x - 6, p.y + 57, p.x + 15, p.y - 7, p.x - 16, p.y - 16};
        renderer.DrawQuad(entrance, 0.22f, 0.19f, 0.13f, 1);
    };
}

void UpdatePlayer(float dt)
{
    PROFILE_SCOPE("level1.UpdatePlayer");
    if (g_Inventory)
        return;
    if (dt > 0.05f)
        dt = 0.05f;
    float previousAttack = g_Attack;
    g_Attack = (std::max)(0.0f, g_Attack - dt);
    PlayerState::RecoverMana(dt);
    g_Invulnerable -= dt;
    g_DodgeCooldown -= dt;
    g_MessageTime -= dt;
    if (g_PlayerActor.IsKnockedBack())
        return;
    Point direction = MakePoint(0, 0);
    if (g_Keys['w'])
    {
        direction.x -= 1;
        direction.y -= 1;
    }
    if (g_Keys['s'])
    {
        direction.x += 1;
        direction.y += 1;
    }
    if (g_Keys['a'])
    {
        direction.x -= 1;
        direction.y += 1;
    }
    if (g_Keys['d'])
    {
        direction.x += 1;
        direction.y -= 1;
    }
    direction = Direction(Point{}, direction);
    if (g_Dodge > 0)
    {
        g_Dodge -= dt;
        MovePlayer(g_Facing, dt * 9);
    }
    else if (direction.x != 0 || direction.y != 0)
    {
        g_Facing = direction;
        Point before = g_PlayerActor.GetWorldPosition();
        MovePlayer(direction, dt * 3);
        g_WalkPhase += Distance(before, g_PlayerActor.GetWorldPosition()) * 8;
    }
    UpdateSwing(previousAttack);
    if (g_Keys['f'])
        Attack();
}

void ConfigurePlayerAndHUD()
{
    g_PlayerActor.name = "LevelOnePlayer";
    g_PlayerActor.canOccupy = [](Vec2 position)
    {
        return g_Map.Walkable(position);
    };
    g_PlayerActor.onUpdate = [](Actor&, float dt)
    {
        UpdatePlayer(dt);
    };
    g_PlayerActor.onRender = [](const Actor& actor, Renderer& renderer)
    {
        Point p = Project(actor.GetWorldPosition());
        g_Models.Draw(renderer, ModelCache::Player, p.x, p.y, g_WalkPhase, 1, 1, true);
        renderer.SetLight(1, p.x, p.y + 30, 160);
    };
    Actor& sword = g_Scene.Create<Actor>(g_PlayerActor);
    sword.name = "Sword";
    sword.SetDepthOffset(0.001f);
    sword.onRender = [](const Actor& actor, Renderer&)
    {
        DrawWeapon(actor.GetWorldPosition());
    };

    Actor& hud = g_Scene.Create<Actor>(g_Scene.Root());
    hud.name = "LevelOneHUD";
    hud.SetLayer(ActorLayer::UI);
    hud.onRender = [](const Actor&, Renderer&)
    {
        DrawHUD();
    };
}

} // namespace

namespace LevelOne
{
void Initialize(Renderer& renderer, int width, int height)
{
    g_Renderer = &renderer;
    Resize(width, height);
    g_Random.seed(std::random_device{}());
    g_Models.Initialize();
    g_Stats = LevelWorld::Stats{};
    g_Health = g_Stats.maxHealth;
    g_Coins = g_Materials = g_WeaponBonus = g_Kills = 0;
    g_Potions = 3;
    g_Time = g_WalkPhase = 0;
    g_Inventory = false;
    std::fill(g_Keys, g_Keys + 256, false);
    ConfigurePlayerAndHUD();
    NewMap();
    if (!g_Models.LoadedFromDisk() && !g_Models.SavedToDisk())
        Message(L"모델 캐시 저장 실패. 현재 실행은 메모리 모델을 사용합니다.");
}

void Shutdown()
{
    g_Renderer = nullptr;
    g_Enemies.clear();
    g_Drops.clear();
    g_MapActors.clear();
    g_Scene.Clear();
}

void Resize(int width, int height)
{
    g_Width = width > 0 ? width : 1;
    g_Height = height > 0 ? height : 1;
}

void OnKeyDown(unsigned char key)
{
    key = static_cast<unsigned char>(std::tolower(key));
    g_Keys[key] = true;
    if (key == 'i')
        g_Inventory = !g_Inventory;
    if (g_Inventory)
        return;
    if (key == 'f')
        Attack();
    else if (key == 'e')
        Interact();
    else if (key == 'q' && g_Potions > 0 && g_Health < g_Stats.maxHealth)
    {
        --g_Potions;
        g_Health += 45;
        if (g_Health > g_Stats.maxHealth)
            g_Health = g_Stats.maxHealth;
        Message(L"물약 사용: 체력 45 회복.");
    }
    else if (key == ' ' && g_DodgeCooldown <= 0 && !g_PlayerActor.IsKnockedBack())
    {
        g_Dodge = 0.18f;
        g_DodgeCooldown = 0.8f;
        g_Invulnerable = 0.25f;
    }
    else if (key == 'r')
        NewMap();
}

void RequestAttack()
{
    Attack();
}

void OnKeyUp(unsigned char key)
{
    g_Keys[static_cast<unsigned char>(std::tolower(key))] = false;
}

void Update(float dt)
{
    PROFILE_SCOPE("level1.Update");
    if (g_Inventory || !g_Renderer)
        return;
    dt = (std::max)(0.0f, (std::min)(0.05f, dt));
    g_Time += dt;
    g_Scene.Update(dt);
    Profiler::Get().Gauge("enemies", double(g_Enemies.size()));
    Profiler::Get().Gauge("drops", double(g_Drops.size()));
    if (g_Health <= 0)
    {
        g_PlayerActor.SetWorldPosition(kCamp);
        g_PlayerActor.ResetHitReaction();
        g_Health = g_Stats.maxHealth;
        g_Invulnerable = 2;
        g_Mana = kMaxMana;
        g_ManaDelay = g_Attack = g_Dodge = 0;
        Message(L"야영지에서 회복했습니다. 경험치와 아이템은 유지됩니다.");
    }
}

void Render()
{
    PROFILE_SCOPE("level1.Render");
    if (!g_Renderer)
        return;
    g_Renderer->BeginScene(0.025f, 0.04f, 0.06f, 1);
    for (int i = 0; i < 16; ++i)
        g_Renderer->SetLight(i, 0, 0, 0);
    g_Scene.Render(*g_Renderer, ActorLayer::Ground, ActorLayer::Overlay);
    g_Renderer->EndScene(g_Time);
    g_Scene.Render(*g_Renderer, ActorLayer::UI, ActorLayer::UI);
}

SceneGraph& Graph()
{
    return g_Scene;
}

MonitorScene CaptureMonitor()
{
    PROFILE_SCOPE("monitor.capture_level1");
    MonitorScene scene;
    scene.id = "level1";
    scene.name = L"안개 사냥터";
    scene.objective = L"몬스터 사냥·아이템 획득·경험치 성장";
    scene.paused = g_Inventory;
    MonitorSettlement camp;
    camp.id = "camp_level1";
    camp.name = L"중앙 야영지";
    camp.kind = "camp";
    camp.mood = L"안전한 휴식 구역";
    camp.disposition = L"미구현";
    camp.stateSource = "scene_rule";
    scene.settlements.push_back(camp);
    MonitorEntity player = DescribeMonitorActor(
        g_PlayerActor,
        scene.id,
        L"플레이어",
        "player",
        g_PlayerActor.IsKnockedBack()
            ? L"넉백"
            : (g_Inventory ? L"인벤토리·일시정지" : (g_Attack > 0 ? L"공격" : L"활동")));
    player.health = g_Health;
    player.maxHealth = g_Stats.maxHealth;
    player.mana = g_Mana;
    player.maxMana = kMaxMana;
    scene.entities.push_back(player);
    for (const Enemy& enemy : g_Enemies)
    {
        const std::wstring state =
            enemy.health <= 0
                ? L"사망·재생성 대기"
                : (enemy.IsKnockedBack()
                       ? L"넉백"
                       : (enemy.windup > 0 ? L"공격 준비" : (enemy.chasing ? L"추격" : L"배회")));
        MonitorEntity entity = DescribeMonitorActor(
            enemy, scene.id, enemy.kind ? L"늑대" : L"슬라임", "monster", state);
        entity.health = (std::max)(0, enemy.health);
        entity.maxHealth = enemy.kind ? 55 : 32;
        entity.alive = enemy.health > 0;
        entity.present = entity.alive;
        scene.entities.push_back(entity);
    }
    return scene;
}
} // namespace LevelOne
