/*
    Quarter-view 2.5D tutorial prototype
    Controls: WASD move, E interact, F attack, SPACE dodge, R restart, ESC quit
*/

#include "stdafx.h"
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <vector>
#include <cstring>

#include "Dependencies\glew.h"
#include "Renderer.h"
#include "Profiler.h"
#include "WorldMonitor.h"
#include "TutorialActors.h"
#include "VillageSociety.h"
#include "PlayerState.h"
#include "SwordCombat.h"
#include <unordered_set>
#include "WorldCollision.h"
#include "WildernessPopulation.h"
#include "TutorialScene.h"

namespace
{

enum QuestState
{
    MEET_ELIA,
    FIND_BOOT,
    FIND_REEDS,
    DEFEAT_CREATURES,
    FIND_BOY,
    RETURN_TO_ELIA,
    QUEST_COMPLETE
};

SceneGraph g_Scene;
Actor& g_PlayerActor = g_Scene.Create<Actor>(g_Scene.Root(), Vec2(-5.5f, -4.5f));
Npc& g_BoyActor =
    g_Scene.Create<Npc>(g_Scene.Root(), Vec2(9.0f, 7.9f), 0.4f, 0.4f, 0.4f, L"아렌", L"", 0.0f);
Npc& g_EliaActor =
    g_Scene.Create<Npc>(g_Scene.Root(), Vec2(-0.5f, -1.0f), 0.4f, 0.4f, 0.4f, L"엘리아", L"", 0.0f);
Actor& g_BootActor = g_Scene.Create<Actor>(g_Scene.Root(), Vec2(4.2f, 3.6f));
Actor& g_ReedsActor = g_Scene.Create<Actor>(g_Scene.Root(), Vec2(7.0f, 6.3f));
Actor& g_LakeActor = g_Scene.Create<Actor>(g_Scene.Root(), Vec2(10.4f, 8.8f));
Renderer* g_Renderer = NULL;
void ConfigureActors();
void ConfigureMonsters();

int g_WindowWidth = 1000;
int g_WindowHeight = 700;
bool g_Keys[256] = {false};

Vec2 g_Facing(0.7f, 0.7f);
int& g_PlayerHealth = PlayerState::Get().health;
float g_HitCooldown = 0.0f;
float g_AttackFlash = 0.0f;
Vec2 g_AttackFacing(0.7f, 0.7f);
std::unordered_set<Actor::Id> g_SwingHits;
float g_DodgeCooldown = 0.0f;
float g_GameTime = 0.0f;
bool g_PlayerMoving = false;

QuestState g_Quest = MEET_ELIA;
VillageSociety g_Society;
bool g_PlayerInTutorial = true;
bool IsWalkable(const Vec2& position);
bool PlacePlayerInVillage(int village);
std::wstring g_Dialogue = L"등불을 따라 회암 마을로 들어가십시오.";
std::wstring g_Speaker = L"안내";
float g_DialogueTimer = 5.0f;

ActorCollection<Npc> g_Npcs(g_Scene, "Npcs");
ActorCollection<Actor> g_Trees(g_Scene, "Trees");
ActorCollection<Actor> g_Houses(g_Scene, "Houses");
ActorCollection<Actor> g_Lanterns(g_Scene, "Lanterns");
ActorCollection<Monster> g_Monsters(g_Scene, "Monsters");
ActorCollection<Animal> g_Animals(g_Scene, "Animals");
WildernessPopulation g_Wilderness(g_Scene, g_PlayerActor);
std::shared_ptr<WorldCollision> g_Collision;

float Distance(const Vec2& a, const Vec2& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

Vec2 Normalize(const Vec2& v)
{
    const float length = std::sqrt(v.x * v.x + v.y * v.y);
    if (length < 0.001f)
        return Vec2();
    return Vec2(v.x / length, v.y / length);
}

Vec2 ProjectRaw(const Vec2& world)
{
    return Vec2((world.x - world.y) * 27.0f, -(world.x + world.y) * 14.0f);
}

Vec2 Project(const Vec2& world)
{
    const Vec2 point = ProjectRaw(world);
    const Vec2 camera = ProjectRaw(g_PlayerActor.GetWorldPosition());
    return Vec2(point.x - camera.x, point.y - camera.y - 35.0f);
}

bool IsVisible(const Vec2& screen, float margin = 140.0f)
{
    return screen.x > -g_WindowWidth * 0.5f - margin && screen.x < g_WindowWidth * 0.5f + margin &&
           screen.y > -g_WindowHeight * 0.5f - margin && screen.y < g_WindowHeight * 0.5f + margin;
}

void ShowDialogue(const std::wstring& speaker, const std::wstring& text, float duration = 4.0f)
{
    g_Speaker = speaker;
    g_Dialogue = text;
    g_DialogueTimer = duration;
}

void ResetSociety()
{
    // Snapshot static collision geometry once; avoid ActorCollection lookups per nav sample.
    std::vector<Vec2> houses, trees;
    for (const Actor& actor : g_Houses)
        if (actor.IsActive())
            houses.push_back(actor.GetWorldPosition());
    for (const Actor& actor : g_Trees)
        if (actor.IsActive())
            trees.push_back(actor.GetWorldPosition());
    const Vec2 lake = g_LakeActor.GetWorldPosition();
    const bool lakeActive = g_LakeActor.IsActive();
    std::uint64_t signature = 14695981039346656037ull;
    const auto hashWord = [&signature](std::uint32_t word)
    {
        for (int byte = 0; byte < 4; ++byte)
            signature = (signature ^ ((word >> (byte * 8)) & 255)) * 1099511628211ull;
    };
    const auto hashPosition = [&hashWord](Vec2 point)
    {
        for (float value : {point.x, point.y})
        {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &value, sizeof(bits));
            hashWord(bits);
        }
    };
    // Bump policy version when bounds, collision radii, or edge sampling change.
    hashWord(4);
    hashWord(20261207u); // Fence collision layout revision.
    hashWord(static_cast<std::uint32_t>(houses.size()));
    for (Vec2 point : houses)
        hashPosition(point);
    hashWord(static_cast<std::uint32_t>(trees.size()));
    for (Vec2 point : trees)
        hashPosition(point);
    hashPosition(lake);
    hashWord(lakeActive ? 1 : 0);
    g_Collision = std::make_shared<WorldCollision>(houses, trees, lake, lakeActive);
    const auto collision = g_Collision;
    g_Society.Reset(
        g_Npcs,
        [collision](Vec2 point)
        {
            return collision->Walkable(point);
        },
        signature);
}

void ResetGame()
{
    PROFILE_SCOPE("tutorial.ResetGame");
    g_PlayerActor.ResetHitReaction();
    g_Facing = Vec2(0.7f, 0.7f);
    PlayerState::Restore();
    g_HitCooldown = 0.0f;
    g_AttackFlash = 0.0f;
    g_DodgeCooldown = 0.0f;
    g_GameTime = 0.0f;
    g_PlayerMoving = false;

    for (size_t i = 0; i < g_Npcs.size(); ++i)
    {
        g_Npcs[i].panicTime = 0.0f;
        g_Npcs[i].SetActive(true);
        g_Npcs[i].SetVisible(true);
        g_Npcs[i].ResetHitReaction();
        g_Npcs[i].wander.home = WorldLayout::Home(i);
        g_Npcs[i].SetWorldPosition(g_Npcs[i].wander.home);
        g_Npcs[i].wander.target = g_Npcs[i].wander.home;
        g_Npcs[i].wander.timer = 0.5f + float(i % 7) * 0.4f;
        g_Npcs[i].wander.phase = 0;
        g_Npcs[i].wander.moving = false;
    }
    ResetSociety();
    g_EliaActor.coins = 15;
    g_BoyActor.coins = 2;
    g_EliaActor.health = g_EliaActor.maxHealth = 100;
    g_BoyActor.health = g_BoyActor.maxHealth = 80;
    g_EliaActor.attackPower = g_BoyActor.attackPower = 0;
    g_Quest = MEET_ELIA;
    g_EliaActor.personality = 0;
    g_BoyActor.personality = 1;
    PlacePlayerInVillage(0);
    g_BoyActor.SetWorldPosition(Vec2(9.0f, 7.9f));
    g_Monsters.clear();
    g_Wilderness.Reset();
    for (size_t i = 0; i < g_Animals.size(); ++i)
    {
        g_Animals[i].SetWorldPosition(g_Animals[i].home);
        g_Animals[i].ResetHitReaction();
        g_Animals[i].alive = true;
        g_Animals[i].health =
            g_Animals[i].kind == Animal::BOAR ? 60 : (g_Animals[i].kind == Animal::WOLF ? 55 : 30);
    }
    ShowDialogue(L"조작 안내", L"WASD 이동  |  E 상호작용  |  F·좌클릭 공격  |  SPACE 회피", 6.0f);
}

struct RoadSegment
{
    Vec2 a, b;
};

const std::vector<RoadSegment> kRoads = []()
{
    std::vector<RoadSegment> roads = {
        {Vec2(-10, 0), Vec2(0, -1)}, {Vec2(0, -1), Vec2(7, 6)}, {Vec2(7, 6), Vec2(9, 7.2f)}};
    for (int v = 0; v < WorldLayout::VillageCount; ++v)
    {
        const Vec2 center = WorldLayout::Center(v);
        roads.push_back({center, WorldLayout::Center((v + 1) % WorldLayout::VillageCount)});
        roads.push_back({Vec2(center.x - 8, center.y), Vec2(center.x + 8, center.y)});
        roads.push_back({Vec2(center.x, center.y - 7), Vec2(center.x, center.y + 7)});
    }
    return roads;
}();

float RoadDistance(const Vec2& p)
{
    float nearest = 1000.0f;
    for (const RoadSegment& road : kRoads)
    {
        float dx = road.b.x - road.a.x, dy = road.b.y - road.a.y;
        float t = ((p.x - road.a.x) * dx + (p.y - road.a.y) * dy) / (dx * dx + dy * dy);
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
        float d = Distance(p, Vec2(road.a.x + t * dx, road.a.y + t * dy));
        if (d < nearest)
            nearest = d;
    }
    return nearest;
}

void InitializeWorld()
{
    PROFILE_SCOPE("tutorial.InitializeWorld");
    g_Npcs.clear();
    for (int i = 0; i < WorldLayout::ResidentCount; ++i)
    {
        const Vec2 home = WorldLayout::Home(i);
        g_Npcs.Emplace(home,
                       0.28f + (i % 4) * 0.06f,
                       0.32f + (i % 5) * 0.04f,
                       0.30f + (i % 3) * 0.07f,
                       L"주민",
                       L"오가는 사람이 있어야 마을도 살아 있는 법이지요.",
                       i * 0.37f);
    }

    g_Houses.clear();
    g_Lanterns.clear();
    for (const VillageState& village : g_Society.villages)
    {
        for (int side : {-1, 1})
            for (int row : {-2, -1, 1, 2})
                g_Houses.Emplace(
                    Vec2(village.center.x + side * 10.0f, village.center.y + row * 5.0f));
        for (int row : {-2, -1, 0, 1, 2})
            g_Lanterns.Emplace(Vec2(village.center.x - 3, village.center.y + row * 5.0f));
        g_Lanterns.Emplace(Vec2(village.center.x + 3, village.center.y));
    }
    g_Lanterns.Emplace(Vec2(-1, -1));
    g_Lanterns.Emplace(Vec2(6, 5));
    for (size_t i = 0; i < g_Npcs.size(); ++i)
    {
        const Vec2 home = WorldLayout::Home(i);
        g_Npcs[i].SetWorldPosition(home);
        g_Npcs[i].wander = {home, home, 1.0f, 0.0f, false};
    }

    g_Trees.clear();
    // Distributed stands with road clearances and open gaps, not a central ring.
    for (int y = WorldLayout::MinY + 1; y < WorldLayout::MaxY; y += 3)
        for (int x = WorldLayout::MinX + 1; x < WorldLayout::MaxX; x += 3)
        {
            unsigned int h = static_cast<unsigned int>((x + 40) * 73856093u) ^
                             static_cast<unsigned int>((y + 40) * 19349663u);
            if (h % 100 > 65)
                continue;
            Vec2 p(x + float(h % 13) * 0.09f, y + float((h >> 8) % 11) * 0.09f);
            bool square = false;
            for (const VillageState& village : g_Society.villages)
                if (Distance(p, village.center) < 19.0f)
                    square = true;
            if (square || RoadDistance(p) < 2.0f || Distance(p, Vec2(10.4f, 8.8f)) < 5.5f)
                continue;
            bool blocked = false;
            for (const Actor& house : g_Houses)
                if (Distance(p, house.GetWorldPosition()) < 3.0f)
                    blocked = true;
            for (const Npc& npc : g_Npcs)
                if (Distance(p, npc.GetWorldPosition()) < 1.4f)
                    blocked = true;
            if (!blocked)
                g_Trees.Emplace(p);
        }

    g_Animals.clear();
    g_Animals.Emplace(
        Animal::DEER, Vec2(16.0f, 5.0f), Vec2(16.0f, 5.0f), Vec2(1.0f, 0.2f), 2.0f, 0.3f, 2, true);
    g_Animals.Emplace(
        Animal::DEER, Vec2(19.0f, 7.0f), Vec2(19.0f, 7.0f), Vec2(-0.4f, 0.8f), 1.2f, 1.1f, 2, true);
    g_Animals.Emplace(Animal::DEER,
                      Vec2(-15.0f, 12.0f),
                      Vec2(-15.0f, 12.0f),
                      Vec2(0.3f, -1.0f),
                      2.8f,
                      2.0f,
                      2,
                      true);
    g_Animals.Emplace(Animal::DEER,
                      Vec2(-20.0f, -12.0f),
                      Vec2(-20.0f, -12.0f),
                      Vec2(0.8f, 0.5f),
                      3.1f,
                      2.8f,
                      2,
                      true);
    g_Animals.Emplace(Animal::BOAR,
                      Vec2(13.0f, -8.0f),
                      Vec2(13.0f, -8.0f),
                      Vec2(-0.6f, 0.3f),
                      1.7f,
                      3.4f,
                      4,
                      true);
    g_Animals.Emplace(Animal::BOAR,
                      Vec2(20.0f, -5.0f),
                      Vec2(20.0f, -5.0f),
                      Vec2(0.4f, 0.7f),
                      2.3f,
                      4.2f,
                      4,
                      true);
    g_Animals.Emplace(Animal::BOAR,
                      Vec2(-18.0f, 20.0f),
                      Vec2(-18.0f, 20.0f),
                      Vec2(0.7f, -0.2f),
                      2.6f,
                      5.1f,
                      4,
                      true);
    g_Animals.Emplace(Animal::WOLF,
                      Vec2(22.0f, 16.0f),
                      Vec2(22.0f, 16.0f),
                      Vec2(-0.8f, -0.2f),
                      1.0f,
                      5.8f,
                      3,
                      true);
    g_Animals.Emplace(Animal::WOLF,
                      Vec2(25.0f, 14.0f),
                      Vec2(25.0f, 14.0f),
                      Vec2(0.3f, -0.7f),
                      1.9f,
                      6.5f,
                      3,
                      true);
    g_Animals.Emplace(Animal::WOLF,
                      Vec2(-22.0f, 5.0f),
                      Vec2(-22.0f, 5.0f),
                      Vec2(0.6f, 0.4f),
                      2.2f,
                      7.2f,
                      3,
                      true);
    ConfigureActors();
    ResetGame();
}

bool InsideLake(const Vec2& point)
{
    const float dx = (point.x - g_LakeActor.GetWorldPosition().x) / 3.5f;
    const float dy = (point.y - g_LakeActor.GetWorldPosition().y) / 2.6f;
    return g_LakeActor.IsActive() && dx * dx + dy * dy < 0.72f;
}

bool IsWalkable(const Vec2& position)
{
    return g_Collision && g_Collision->Walkable(position);
}

void TryMove(const Vec2& delta)
{
    if (!g_PlayerActor.IsActive())
        return;
    Vec2 nextX(g_PlayerActor.GetWorldPosition().x + delta.x, g_PlayerActor.GetWorldPosition().y);
    if (IsWalkable(nextX))
        g_PlayerActor.SetWorldPosition(Vec2(nextX.x, g_PlayerActor.GetWorldPosition().y));
    Vec2 nextY(g_PlayerActor.GetWorldPosition().x, g_PlayerActor.GetWorldPosition().y + delta.y);
    if (IsWalkable(nextY))
        g_PlayerActor.SetWorldPosition(Vec2(g_PlayerActor.GetWorldPosition().x, nextY.y));
}

bool FindSafeSpawn(Vec2 origin, Vec2& result)
{
    for (int ring = 0; ring <= 24; ++ring)
        for (int sample = 0; sample < (ring == 0 ? 1 : 32); ++sample)
        {
            const float angle = sample * 6.2831853f / 32;
            const Vec2 point(origin.x + std::cos(angle) * ring * 0.25f,
                             origin.y + std::sin(angle) * ring * 0.25f);
            bool clear = IsWalkable(point);
            for (int side = 0; side < 8 && clear; ++side)
            {
                const float direction = side * 6.2831853f / 8;
                clear = IsWalkable(Vec2(point.x + std::cos(direction) * 0.65f,
                                        point.y + std::sin(direction) * 0.65f));
            }
            for (const Npc& npc : g_Npcs)
                if (npc.IsActive() && Distance(point, npc.GetWorldPosition()) < 0.9f)
                    clear = false;
            if (Distance(point, g_EliaActor.GetWorldPosition()) < 1.0f ||
                Distance(point, g_BoyActor.GetWorldPosition()) < 1.0f)
                clear = false;
            if (clear)
            {
                result = point;
                return true;
            }
        }
    return false;
}

bool PlacePlayerInVillage(int village)
{
    if (village < 0 || village >= int(g_Society.villages.size()))
        return false;
    Vec2 spawn;
    const Vec2 center = g_Society.villages[village].center;
    if (!FindSafeSpawn(Vec2(center.x, center.y - 2.5f), spawn))
    {
        Profiler::Get().Count("spawn.safe_position_failed");
        return false;
    }
    g_PlayerActor.SetWorldPosition(spawn);
    g_PlayerActor.ResetHitReaction();
    g_PlayerMoving = false;
    g_AttackFlash = g_DodgeCooldown = 0;
    g_HitCooldown = 1.2f;
    std::fill(g_Keys, g_Keys + 256, false);
    if (g_Quest == RETURN_TO_ELIA)
    {
        Vec2 companion;
        if (FindSafeSpawn(Vec2(spawn.x + 1.2f, spawn.y), companion))
            g_BoyActor.SetWorldPosition(companion);
    }
    return true;
}

void Interact()
{
    if (!g_PlayerActor.IsActive())
        return;
    if (g_EliaActor.IsActive() &&
        Distance(g_PlayerActor.GetWorldPosition(), g_EliaActor.GetWorldPosition()) < 1.35f)
    {
        if (g_Quest == MEET_ELIA)
        {
            g_Quest = FIND_BOOT;
            ShowDialogue(L"엘리아",
                         L"동생이 호수에서 돌아가신 어머니의 목소리를 들었대요. 제발 찾아주세요.",
                         5.0f);
        }
        else if (g_Quest == RETURN_TO_ELIA)
        {
            g_Quest = QUEST_COMPLETE;
            g_BoyActor.SetWorldPosition(Vec2(-0.1f, -1.6f));
            ShowDialogue(
                L"엘리아",
                L"당신은 작은 생명 하나를 구했어요. 하지만 제게는 그 아이가 세상 전부예요.",
                7.0f);
        }
        else
        {
            ShowDialogue(L"엘리아", L"아렌을 찾아주세요. 동쪽 길이 숲과 호수로 이어져요.");
        }
        return;
    }

    if (g_BootActor.IsActive() && g_Quest == FIND_BOOT &&
        Distance(g_PlayerActor.GetWorldPosition(), g_BootActor.GetWorldPosition()) < 1.1f)
    {
        g_Quest = FIND_REEDS;
        ShowDialogue(L"단서", L"흠뻑 젖은 아이의 장화다. 젖은 발자국이 호수 쪽으로 이어진다.");
        return;
    }

    if (g_ReedsActor.IsActive() && g_Quest == FIND_REEDS &&
        Distance(g_PlayerActor.GetWorldPosition(), g_ReedsActor.GetWorldPosition()) < 1.1f)
    {
        g_Quest = DEFEAT_CREATURES;
        g_Monsters.clear();
        g_Monsters.Emplace(Vec2(7.8f, 6.9f), 32, true);
        g_Monsters.Emplace(Vec2(6.5f, 7.5f), 32, true);
        ConfigureMonsters();
        ShowDialogue(L"검은 갈대",
                     L"갈대가 당신의 이름을 속삭인다. 안개 속에서 무언가 기어 나온다.");
        return;
    }

    if (g_BoyActor.IsActive() && g_Quest == FIND_BOY &&
        Distance(g_PlayerActor.GetWorldPosition(), g_BoyActor.GetWorldPosition()) < 1.35f)
    {
        g_Quest = RETURN_TO_ELIA;
        ShowDialogue(L"아렌",
                     L"엄마가 호수는 우리를 기억한다고 했어요. 이제 당신도 알아본 것 같아요.",
                     6.0f);
        return;
    }

    for (size_t i = 0; i < g_Npcs.size(); ++i)
    {
        if (g_Npcs[i].IsActive() &&
            Distance(g_PlayerActor.GetWorldPosition(), g_Npcs[i].GetWorldPosition()) < 1.1f)
        {
            ShowDialogue(g_Npcs[i].displayName,
                         g_Society.villages[g_Npcs[i].village].chaos >= 30 ||
                                 g_Npcs[i].panicTime > 0
                             ? L"다가오지 마세요! 당신과 이야기하고 싶지 않아요."
                             : g_Npcs[i].line + L" [직업: " + g_Society.JobName(g_Npcs[i]) +
                                   L" / 소지금: " + std::to_wstring(g_Npcs[i].coins) + L"]");
            return;
        }
    }

    ShowDialogue(L"안내", L"주변에 상호작용할 대상이 없습니다.", 1.5f);
}

bool Attack(const Vec2* aim = nullptr)
{
    if (!g_PlayerActor.IsActive() || g_PlayerActor.IsKnockedBack())
        return false;
    if (g_AttackFlash > 0.0f || PlayerState::Get().mana < PlayerState::AttackManaCost)
        return false;
    PlayerState::Get().mana -= PlayerState::AttackManaCost;
    PlayerState::Get().manaDelay = PlayerState::ManaRecoveryDelay;
    g_AttackFlash = SwordCombat::Duration;
    g_AttackFacing = aim ? *aim : g_Facing;
    if (aim)
        g_Facing = *aim;
    g_SwingHits.clear();
    return true;
}

void UpdateSwordSwing(float previous)
{
    if (previous <= 0 || g_PlayerActor.IsKnockedBack())
        return;
    PROFILE_SCOPE("tutorial.UpdateSwordSwing");
    const int attackPower = PlayerState::Get().stats.attack + PlayerState::Get().weaponBonus;
    const Vec2 origin = g_PlayerActor.GetWorldPosition();
    const auto canHit = [&](const Actor& actor)
    {
        return g_SwingHits.find(actor.GetId()) == g_SwingHits.end() &&
               SwordCombat::Hits(
                   origin, g_AttackFacing, actor.GetWorldPosition(), previous, g_AttackFlash) &&
               SwordCombat::ClearLine(origin, actor.GetWorldPosition(), IsWalkable);
    };
    g_Wilderness.Attack(origin, g_AttackFacing, attackPower, previous, g_AttackFlash, g_SwingHits);

    // Quest actors (Elia and Aren) are deliberately excluded from damage targets.
    for (size_t residentIndex = 0; residentIndex < g_Npcs.size(); ++residentIndex)
    {
        Npc& npc = g_Npcs[residentIndex];
        if (!npc.IsActive() || npc.health <= 0)
            continue;

        const Vec2 position = npc.GetWorldPosition();
        if (!canHit(npc))
            continue;
        g_SwingHits.insert(npc.GetId());

        npc.health = (std::max)(0, npc.health - (std::max)(1, attackPower - npc.defense));
        g_Society.RecordAssault(npc, g_Npcs);
        npc.BeginHitReaction(origin);
        for (size_t witnessIndex = 0; witnessIndex < g_Npcs.size(); ++witnessIndex)
        {
            Npc& witness = g_Npcs[witnessIndex];
            if (witness.health > 0 && Distance(position, witness.GetWorldPosition()) < 8.0f)
                witness.panicTime = witness.personality == 1 ? 18.0f : 12.0f;
        }
        if (npc.health == 0)
        {
            npc.wander.moving = false;
            npc.ResetHitReaction();
            npc.SetActive(false);
            npc.SetVisible(false);
        }
        ShowDialogue(L"마을 소식", L"주민이 공격받았습니다. 목격자들이 소식을 전합니다.", 3.0f);
    }

    for (size_t i = 0; i < g_Monsters.size(); ++i)
    {
        Monster& monster = g_Monsters[i];
        if (!monster.IsActive() || !monster.alive)
            continue;
        if (canHit(monster))
        {
            g_SwingHits.insert(monster.GetId());
            monster.health = (std::max)(0, monster.health - attackPower);
            monster.BeginHitReaction(g_PlayerActor.GetWorldPosition());
            if (monster.health <= 0)
            {
                monster.alive = false;
                monster.ResetHitReaction();
            }
        }
    }

    for (size_t i = 0; i < g_Animals.size(); ++i)
    {
        Animal& animal = g_Animals[i];
        if (!animal.IsActive() || !animal.alive)
            continue;
        const Vec2 toward(animal.GetWorldPosition().x - g_PlayerActor.GetWorldPosition().x,
                          animal.GetWorldPosition().y - g_PlayerActor.GetWorldPosition().y);
        if (canHit(animal))
        {
            g_SwingHits.insert(animal.GetId());
            animal.health = (std::max)(0, animal.health - attackPower);
            animal.BeginHitReaction(g_PlayerActor.GetWorldPosition());
            animal.direction = Normalize(toward);
            if (animal.health <= 0)
            {
                animal.alive = false;
                animal.ResetHitReaction();
            }
        }
    }
}

void Dodge()
{
    if (g_DodgeCooldown > 0.0f || g_PlayerActor.IsKnockedBack())
        return;
    g_DodgeCooldown = 0.8f;
    TryMove(Vec2(g_Facing.x * 1.1f, g_Facing.y * 1.1f));
}

void UpdateMonster(Monster& monster, float deltaTime)
{
    if (!g_PlayerActor.IsActive() || g_Quest != DEFEAT_CREATURES)
        return;
    if (!monster.alive || monster.IsKnockedBack())
        return;
    Vec2 direction =
        Normalize(Vec2(g_PlayerActor.GetWorldPosition().x - monster.GetWorldPosition().x,
                       g_PlayerActor.GetWorldPosition().y - monster.GetWorldPosition().y));
    monster.modelDirection = ModelDirection(direction, monster.modelDirection, deltaTime);
    monster.SetWorldPosition(Vec2(monster.GetWorldPosition().x + (direction.x * 0.75f * deltaTime),
                                  monster.GetWorldPosition().y));
    monster.SetWorldPosition(
        Vec2(monster.GetWorldPosition().x,
             monster.GetWorldPosition().y + (direction.y * 0.75f * deltaTime)));

    if (Distance(g_PlayerActor.GetWorldPosition(), monster.GetWorldPosition()) < 0.65f &&
        g_HitCooldown <= 0.0f)
    {
        g_PlayerHealth =
            (std::max)(0, g_PlayerHealth - (std::max)(1, 12 - PlayerState::Get().stats.defense));
        g_HitCooldown = 0.7f;
        g_PlayerActor.BeginHitReaction(monster.GetWorldPosition());
        g_AttackFlash = 0;
        ShowDialogue(L"전투 안내", L"공격받았습니다. 적이 다가올 때 SPACE로 회피하십시오.", 2.5f);
        if (g_PlayerHealth <= 0)
        {
            PlayerState::Restore();
            PlacePlayerInVillage(0);
            g_PlayerActor.ResetHitReaction();
            ShowDialogue(L"안내", L"마을의 등불이 당신을 어둠 속에서 끌어냈습니다.", 3.0f);
        }
    }
}

void UpdateAnimal(Animal& animal, float deltaTime)
{
    if (!animal.IsActive() || !animal.alive || animal.IsKnockedBack())
        return;
    const float playerDistance =
        Distance(g_PlayerActor.GetWorldPosition(), animal.GetWorldPosition());
    animal.changeTimer -= deltaTime;

    if (animal.kind == Animal::DEER && playerDistance < 5.0f)
        animal.direction =
            Normalize(Vec2(animal.GetWorldPosition().x - g_PlayerActor.GetWorldPosition().x,
                           animal.GetWorldPosition().y - g_PlayerActor.GetWorldPosition().y));
    else if (animal.kind == Animal::WOLF && playerDistance < 6.5f)
    {
        animal.direction =
            Normalize(Vec2(g_PlayerActor.GetWorldPosition().x - animal.GetWorldPosition().x,
                           g_PlayerActor.GetWorldPosition().y - animal.GetWorldPosition().y));
        if (g_PlayerActor.IsActive() && playerDistance < 0.75f && g_HitCooldown <= 0.0f)
        {
            g_PlayerHealth = (std::max)(
                0, g_PlayerHealth - (std::max)(1, 18 - PlayerState::Get().stats.defense));
            g_HitCooldown = 0.7f;
            g_PlayerActor.BeginHitReaction(animal.GetWorldPosition());
            g_AttackFlash = 0;
            ShowDialogue(L"전투 안내", L"늑대에게 공격받았습니다. 회피 후 반격하십시오.", 2.0f);
        }
    }
    else if (animal.changeTimer <= 0.0f)
    {
        const float seed = g_GameTime * 0.31f + animal.animationOffset * 2.7f;
        animal.direction = Normalize(Vec2(std::sin(seed), std::cos(seed * 1.37f)));
        animal.changeTimer = 2.0f + std::fmod(animal.animationOffset, 2.5f);
    }

    const float speed =
        animal.kind == Animal::DEER ? 1.35f : (animal.kind == Animal::WOLF ? 1.1f : 0.62f);
    Vec2 next(animal.GetWorldPosition().x + animal.direction.x * speed * deltaTime,
              animal.GetWorldPosition().y + animal.direction.y * speed * deltaTime);
    if (Distance(next, animal.home) > 8.0f && playerDistance >= 5.0f)
        animal.direction = Normalize(Vec2(animal.home.x - animal.GetWorldPosition().x,
                                          animal.home.y - animal.GetWorldPosition().y));
    else if (IsWalkable(next))
        animal.SetWorldPosition(next);
    else
        animal.direction = Vec2(-animal.direction.y, animal.direction.x);
}

bool NpcStepClear(const Vec2& p, Actor::Id self)
{
    if (!IsWalkable(p) || Distance(p, g_EliaActor.GetWorldPosition()) < 0.85f ||
        Distance(p, g_BoyActor.GetWorldPosition()) < 0.65f ||
        Distance(p, g_PlayerActor.GetWorldPosition()) < 0.65f)
        return false;
    for (size_t j = 0; j < g_Npcs.size(); ++j)
        if (g_Npcs[j].IsActive() && g_Npcs[j].GetId() != self &&
            Distance(p, g_Npcs[j].GetWorldPosition()) < 0.6f)
            return false;
    return true;
}

bool ReportIntrusion(Npc& npc, float dt)
{
    npc.witnessCooldown = (std::max)(0.0f, npc.witnessCooldown - dt);
    const Vec2 position = npc.GetWorldPosition();
    if (npc.reportTime <= 0 && npc.witnessCooldown <= 0)
    {
        npc.witnessCooldown = 1;
        auto observe = [&](const auto& beast)
        {
            const Vec2 site = beast.GetWorldPosition();
            if (!beast.alive || !beast.IsActive() || Distance(position, site) > 7)
                return false;
            for (int v = 0; v < WorldLayout::VillageCount; ++v)
            {
                const Vec2 center = WorldLayout::Center(v);
                if (std::fabs(site.x - center.x) > 17 || std::fabs(site.y - center.y) > 17)
                    continue;
                if (!SwordCombat::ClearLine(position, site, IsWalkable))
                    return false;
                npc.reportVillage = v;
                npc.intrusionSite = site;
                npc.reportTime = 45;
                npc.route.clear();
                npc.routeRetry = 0;
                return true;
            }
            return false;
        };
        for (const Animal& animal : g_Animals)
            if (animal.kind != Animal::DEER && observe(animal))
                break;
        if (npc.reportTime <= 0)
            for (const auto& monster : g_Wilderness.Monsters())
                if (observe(monster))
                    break;
    }
    if (npc.reportTime <= 0)
        return false;
    Npc* guard = nullptr;
    float nearest = 1e6f;
    for (size_t i = 0; i < g_Npcs.size(); ++i)
    {
        Npc& candidate = g_Npcs[i];
        const float distance = Distance(position, candidate.GetWorldPosition());
        if (candidate.occupation == 0 && candidate.village == npc.reportVillage &&
            candidate.IsActive() && candidate.health > 0 && distance < nearest)
        {
            nearest = distance;
            guard = &candidate;
        }
    }
    if (!guard)
        return false;
    npc.activity = L"짐승 침입을 알리러 가는 중";
    if (nearest > 3 || !SwordCombat::ClearLine(position, guard->GetWorldPosition(), IsWalkable))
    {
        if (!npc.route.empty() && Distance(npc.route.back(), guard->GetWorldPosition()) > 3)
            npc.route.clear();
        g_Society.MoveTo(npc, guard->GetWorldPosition(), dt * 1.5f);
        return true;
    }
    guard->intrusionSite = npc.intrusionSite;
    guard->reportTime = 45;
    g_Society.Announce("intrusion_" + std::to_string(npc.reportVillage),
                       L"주민이 울타리 안에서 짐승을 목격해 경비병에게 알렸다.",
                       npc.reportVillage, g_Npcs);
    npc.reportTime = 0;
    npc.witnessCooldown = 15;
    npc.route.clear();
    return true;
}

void UpdateNpc(Npc& npc, float dt)
{
    if (!npc.IsActive())
        return;

    npc.combatCooldown = (std::max)(0.0f, npc.combatCooldown - dt);
    NpcWander& state = npc.wander;
    npc.panicTime = (std::max)(0.0f, npc.panicTime - dt);
    if (npc.IsKnockedBack())
    {
        state.moving = false;
        return;
    }
    const Vec2 position = npc.GetWorldPosition();
    const Vec2 player = g_PlayerActor.GetWorldPosition();
    npc.reportTime = (std::max)(0.0f, npc.reportTime - dt);
    // Hold position to counterattack while the wilderness combat update resolves hits.
    if (npc.occupation == 7 && npc.reportTime > 0)
    {
        for (const RoamingMonster& monster : g_Wilderness.Monsters())
        {
            const Vec2 enemy = monster.GetWorldPosition();
            if (!monster.alive || Distance(position, enemy) > 1.8f ||
                !SwordCombat::ClearLine(position, enemy, IsWalkable))
                continue;
            npc.activity = L"습격 대응 · 반격";
            npc.wander.moving = false;
            return;
        }
    }
    if (npc.occupation != 0 && ReportIntrusion(npc, dt))
        return;
    if (npc.occupation == 0)
    {
        Actor* target = nullptr;
        int* health = nullptr;
        bool* alive = nullptr;
        RoamingMonster* roaming = nullptr;
        int bestPriority = 4;
        float bestDistance = 1e6f;
        const Vec2 center = WorldLayout::Center(npc.village);
        auto consider = [&](auto& beast, bool attackingResident, RoamingMonster* wild)
        {
            if (!beast.alive || !beast.IsActive())
                return;
            const Vec2 p = beast.GetWorldPosition();
            const float distance = Distance(position, p);
            if ((std::max)(std::fabs(center.x - p.x), std::fabs(center.y - p.y)) >
                    WorldLayout::VillageRadius + (attackingResident ? 25 : 3) &&
                (npc.reportTime <= 0 || Distance(npc.intrusionSite, p) > 9))
                return;
            const bool inside = std::fabs(p.x - center.x) <= WorldLayout::VillageRadius &&
                                std::fabs(p.y - center.y) <= WorldLayout::VillageRadius;
            if (!inside && !attackingResident && distance > 9)
                return;
            const bool pursuing = npc.defenseTarget == beast.GetId();
            const int priority = inside ? (pursuing ? 0 : 1) : (attackingResident ? 2 : 3);
            if (priority > bestPriority || (priority == bestPriority && distance >= bestDistance))
                return;
            bestPriority = priority;
            bestDistance = distance;
            target = &beast;
            health = &beast.health;
            alive = &beast.alive;
            roaming = wild;
        };
        auto& monsters = g_Wilderness.Monsters();
        for (size_t i = 0; i < monsters.size(); ++i)
            consider(monsters[i], monsters[i].threateningResident, &monsters[i]);
        for (size_t i = 0; i < g_Animals.size(); ++i)
            if (g_Animals[i].kind != Animal::DEER)
                consider(g_Animals[i], false, nullptr);
        for (size_t i = 0; i < g_Monsters.size(); ++i)
            consider(g_Monsters[i], false, nullptr);
        const Actor::Id nextTarget = target ? target->GetId() : 0;
        if (npc.defenseTarget != nextTarget)
        {
            npc.defenseTarget = nextTarget;
            npc.route.clear();
            npc.routeIndex = 0;
            npc.routeRetry = 0;
        }
        if (!target && npc.reportTime > 0)
        {
            npc.activity = L"주민 제보 · 침입 현장 출동";
            if (!npc.route.empty() && Distance(npc.route.back(), npc.intrusionSite) > 2)
                npc.route.clear();
            if (g_Society.MoveTo(npc, npc.intrusionSite, dt * 2))
                npc.reportTime = 0;
            return;
        }
        if (target)
        {
            npc.activity = L"마을 방어 · 주민 구호";
            const Vec2 p = target->GetWorldPosition();
            if (Distance(position, p) > 1.8f || !SwordCombat::ClearLine(position, p, IsWalkable))
            {
                if (!npc.route.empty() && Distance(npc.route.back(), p) > 3)
                    npc.route.clear();
                g_Society.MoveTo(npc, p, dt * 2);
            }
            else if (npc.combatCooldown <= 0)
            {
                npc.combatCooldown = 0.9f;
                *health = (std::max)(0, *health - npc.attackPower);
                target->BeginHitReaction(position);
                if (*health == 0)
                {
                    *alive = false;
                    if (roaming)
                        roaming->respawn = 2;
                    ++npc.cargo;
                    Profiler::Get().Count("society.guard_defense_kills");
                }
            }
            return;
        }
    }
    if (npc.panicTime > 0 || (g_PlayerInTutorial && g_Society.villages[npc.village].chaos >= 30 &&
                              Distance(position, player) < 5.0f))
    {
        npc.activity = L"공포·도주";
        npc.route.clear();
        npc.routeRetry = 0;
        state.moving = false;
        state.timer = 0.5f;
        state.target = position;
        Vec2 away = Normalize(Vec2(position.x - player.x, position.y - player.y));
        if (Distance(position, player) < 0.01f)
            away = Vec2(1.0f, 0.0f);
        // Try alternate escape directions when a building blocks the direct route.
        for (int attempt = 0; attempt < 7; ++attempt)
        {
            const float angle = (attempt % 2 ? 1.0f : -1.0f) * ((attempt + 1) / 2) * 0.5f;
            const Vec2 direction(away.x * std::cos(angle) - away.y * std::sin(angle),
                                 away.x * std::sin(angle) + away.y * std::cos(angle));
            const float step = 1.6f * dt;
            const Vec2 next(position.x + direction.x * step, position.y + direction.y * step);
            if (NpcStepClear(next, npc.GetId()))
            {
                npc.SetWorldPosition(next);
                state.moving = true;
                state.phase += step * 9.0f;
                break;
            }
        }
        return;
    }
    if (g_PlayerInTutorial && g_DialogueTimer > 0 && g_Speaker == npc.displayName)
    {
        state.moving = false;
        npc.activity = L"플레이어와 대화";
        return;
    }
    g_Society.UpdateResident(npc, dt);
}

void Update(float deltaTime)
{
    PROFILE_SCOPE("tutorial.Update");
    PlayerState::RecoverMana(deltaTime);
    g_PlayerInTutorial = true;
    g_Society.Update(deltaTime, g_Npcs);
    if (g_Quest >= DEFEAT_CREATURES)
        g_Society.Announce("mist_creatures", L"회암 호숫가에서 안개 생물이 목격됐다", 0, g_Npcs);
    if (g_Quest == QUEST_COMPLETE)
        g_Society.Announce("aren_returned", L"아렌이 무사히 회암 마을로 돌아왔다", 0, g_Npcs);
    g_GameTime += deltaTime;
    if (g_DialogueTimer > 0.0f)
        g_DialogueTimer -= deltaTime;
    if (g_HitCooldown > 0.0f)
        g_HitCooldown -= deltaTime;
    const float previousAttack = g_AttackFlash;
    g_AttackFlash = (std::max)(0.0f, g_AttackFlash - deltaTime);
    if (g_DodgeCooldown > 0.0f)
        g_DodgeCooldown -= deltaTime;

    Vec2 movement;
    g_PlayerMoving = false;
    if (g_Keys['w'])
    {
        movement.x -= 1.0f;
        movement.y -= 1.0f;
    }
    if (g_Keys['s'])
    {
        movement.x += 1.0f;
        movement.y += 1.0f;
    }
    if (g_Keys['a'])
    {
        movement.x -= 1.0f;
        movement.y += 1.0f;
    }
    if (g_Keys['d'])
    {
        movement.x += 1.0f;
        movement.y -= 1.0f;
    }

    if (g_PlayerActor.IsActive() && !g_PlayerActor.IsKnockedBack() &&
        (movement.x != 0.0f || movement.y != 0.0f))
    {
        g_PlayerMoving = true;
        movement = Normalize(movement);
        g_Facing = movement;
        const float speed = WorldLayout::PlayerSpeed;
        TryMove(Vec2(movement.x * speed * deltaTime, movement.y * speed * deltaTime));
    }

    UpdateSwordSwing(previousAttack);
    if (g_Keys['f'])
        Attack();
    if (g_Quest == DEFEAT_CREATURES)
    {
        bool living = false;
        for (const Monster& monster : g_Monsters)
            if (monster.IsActive() && monster.alive)
                living = true;
        if (!living)
        {
            g_Quest = FIND_BOY;
            ShowDialogue(
                L"안내", L"괴물들이 호숫물로 녹아내렸습니다. 실종된 소년을 찾으십시오.", 4);
        }
    }
    if (g_PlayerHealth <= 0)
    {
        PlayerState::Restore();
        PlacePlayerInVillage(0);
        g_PlayerActor.ResetHitReaction();
        ShowDialogue(L"안내", L"마을의 등불이 당신을 어둠 속에서 끌어냈습니다.", 3.0f);
    }

    if (g_BoyActor.IsActive() && g_Quest == RETURN_TO_ELIA)
    {
        const Vec2 followDirection =
            Normalize(Vec2(g_PlayerActor.GetWorldPosition().x - g_BoyActor.GetWorldPosition().x,
                           g_PlayerActor.GetWorldPosition().y - g_BoyActor.GetWorldPosition().y));
        if (Distance(g_PlayerActor.GetWorldPosition(), g_BoyActor.GetWorldPosition()) > 0.9f)
        {
            g_BoyActor.SetWorldPosition(
                Vec2(g_BoyActor.GetWorldPosition().x + (followDirection.x * 3.4f * deltaTime),
                     g_BoyActor.GetWorldPosition().y));
            g_BoyActor.SetWorldPosition(
                Vec2(g_BoyActor.GetWorldPosition().x,
                     g_BoyActor.GetWorldPosition().y + (followDirection.y * 3.4f * deltaTime)));
        }
    }
}

void DrawGameText(
    float x, float y, const std::wstring& text, float r = 0.9f, float g = 0.9f, float b = 0.82f)
{
    g_Renderer->DrawText(x, y, text, r, g, b);
}

void DrawGroundTile(const Vec2& world)
{
    int x = static_cast<int>(std::floor(world.x));
    int y = static_cast<int>(std::floor(world.y));
    Vec2 screen = Project(world);
    if (!IsVisible(screen, 70.0f))
        return;
    float r = 0.16f, g = 0.25f, b = 0.18f;
    bool isLake = false;
    bool isVillage = false;

    const float lakeX = (world.x - g_LakeActor.GetWorldPosition().x) / 4.0f;
    const float lakeY = (world.y - g_LakeActor.GetWorldPosition().y) / 3.1f;
    if (g_LakeActor.IsActive() && lakeX * lakeX + lakeY * lakeY < 1.0f)
    {
        isLake = true;
        r = 0.07f;
        g = 0.20f;
        b = 0.25f;
        const float shimmer = 0.02f * std::sin(g_GameTime * 1.4f + x * 0.7f + y);
        g += shimmer;
        b += shimmer;
    }
    else if (RoadDistance(world) < 1.35f)
    {
        isVillage = true;
        r = 0.43f;
        g = 0.39f;
        b = 0.30f;
    }
    else if (RoadDistance(world) < 1.85f)
    {
        r = 0.25f;
        g = 0.24f;
        b = 0.18f;
    }
    else if ((x + y) % 2 == 0)
    {
        r += 0.015f;
        g += 0.018f;
        b += 0.01f;
    }

    if (isLake)
        g_Renderer->DrawDiamond(screen.x, screen.y, 0, 56, 30, r, g, b, 1);
    else
        g_Renderer->DrawResource(isVillage                     ? "Terrain_Gravel_PBR_Tile"
                                 : RoadDistance(world) < 1.85f ? "Terrain_DampEarth_PBR_Tile"
                                                               : "Outdoor_Ground_DirtMoss_12x8m",
                                 screen.x,
                                 screen.y,
                                 isVillage || RoadDistance(world) < 1.85f ? 0.58f : 0.12f);
}

void DrawGrassDetail(const Vec2& world)
{
    const Vec2 p = Project(world);
    if (!IsVisible(p) || RoadDistance(world) < 2.0f)
        return;
    const unsigned seed = unsigned(int(world.x) * 73856093u) ^
                          unsigned(int(world.y) * 19349663u);
    if (seed % 5 == 0)
        g_Renderer->DrawResource("Grass_Tuft_Outdoor", p.x, p.y, 0.65f);
}
void DrawLakeEffects(const Vec2& position)
{
    const Vec2 lakeCenter = Project(position);
    if (!IsVisible(lakeCenter, 300.0f))
        return;
    for (int i = 0; i < 5; ++i)
    {
        const float phase = std::fmod(g_GameTime * (14.0f + i * 2.0f) + i * 31.0f, 150.0f);
        const float alpha = (1.0f - phase / 150.0f) * 0.16f;
        g_Renderer->DrawCircle(lakeCenter.x + (i - 2) * 36.0f,
                               lakeCenter.y + i * 5.0f,
                               0.0f,
                               42.0f + phase,
                               9.0f + phase * 0.18f,
                               0.38f,
                               0.68f,
                               0.72f,
                               alpha);
        g_Renderer->DrawCircle(lakeCenter.x + (i - 2) * 36.0f,
                               lakeCenter.y + i * 5.0f,
                               0.0f,
                               34.0f + phase,
                               5.0f + phase * 0.15f,
                               0.06f,
                               0.20f,
                               0.25f,
                               alpha);
    }
}

void DrawHouse(const Vec2& position, int index)
{
    const Vec2 p = Project(position);
    if (!IsVisible(p, 240))
        return;
    g_Renderer->DrawResource("Village_House", p.x, p.y, 1.05f);
    g_Renderer->DrawResource(index % 2 ? "Barrel_Hooped" : "Crate", p.x + 46, p.y - 8, 0.7f);
}

void DrawTree(const Vec2& position, int index)
{
    const Vec2 p = Project(position);
    if (IsVisible(p, 220))
    {
        const Vec2 player = Project(g_PlayerActor.GetWorldPosition());
        const bool obscuresPlayer =
            std::fabs(player.x - p.x) < 55 && player.y > p.y && player.y < p.y + 145;
        g_Renderer->DrawResource(index % 3 ? "Tree_Oak" : "Tree_Pine",
                                 p.x,
                                 p.y,
                                 0.65f + (index % 5) * 0.07f,
                                 0,
                                 0,
                                 obscuresPlayer ? 0.3f : 1.0f);
    }
}

void DrawCharacter(const Vec2& position,
                   float r,
                   float g,
                   float b,
                   bool player,
                   float npcMotion = 0.0f,
                   float npcPhase = 0.0f,
                   float npcDirection = 0.0f)
{
    const Vec2 p = Project(position);
    if (!IsVisible(p))
        return;
    const float motion = player ? (g_PlayerMoving ? 1.0f : 0.0f) : npcMotion;
    const float phase = motion > 0.05f ? (player ? g_GameTime * 10 : npcPhase) : 0;
    const float direction = player ? (std::atan2(g_Facing.y, g_Facing.x) + 3.141593f) / 1.570796f : npcDirection;
    g_Renderer->DrawCircle(p.x + 3, p.y, 0, 28, 9, 0.01f, 0.02f, 0.025f, 0.3f);
    g_Renderer->DrawResource("Human_7H", p.x, p.y, 1, phase, direction);
}

void DrawMonster(const Monster& monster)
{
    const Vec2 p = Project(monster.GetWorldPosition());
    if (IsVisible(p))
        g_Renderer->DrawResource("Tiger",
                                 p.x,
                                 p.y,
                                 0.85f,
                                 monster.IsKnockedBack() ? 0 : g_GameTime * 8,
                                 monster.modelDirection);
}

void DrawAnimal(const Animal& animal)
{
    const Vec2 p = Project(animal.GetWorldPosition());
    if (!IsVisible(p))
        return;
    const char* model = animal.kind == Animal::DEER   ? "Deer"
                        : animal.kind == Animal::WOLF ? "Wolf"
                                                      : "Tiger";
    g_Renderer->DrawResource(model,
                             p.x,
                             p.y,
                             0.8f,
                             animal.IsKnockedBack() ? 0 : g_GameTime * 8 + animal.animationOffset);
}

void DrawLantern(const Vec2& position)
{
    const Vec2 p = Project(position);
    if (!IsVisible(p))
        return;
    g_Renderer->DrawResource("Streetlamp_Complete", p.x, p.y, 1.0f);

    g_Renderer->DrawEffect(p.x, p.y + 67, 13, 21, 1, g_GameTime);
}

void DrawMarker(const Vec2& position, float r, float g, float b)
{
    const Vec2 p = Project(position);
    const float hover = 5.0f * std::sin(g_GameTime * 3.0f);
    g_Renderer->DrawDiamond(p.x, p.y + 78.0f + hover, 0.0f, 18.0f, 24.0f, r, g, b, 0.95f);
}

std::wstring ObjectiveText()
{
    switch (g_Quest)
    {
    case MEET_ELIA:
        return L"마을 광장에서 엘리아와 대화하십시오 [E]";
    case FIND_BOOT:
        return L"동쪽 숲길을 따라가 아렌의 흔적을 찾으십시오";
    case FIND_REEDS:
        return L"젖은 발자국을 따라 호수로 이동하십시오";
    case DEFEAT_CREATURES:
        return L"안개 괴물을 물리치십시오 [F·좌클릭 공격 / SPACE 회피]";
    case FIND_BOY:
        return L"호숫가에서 아렌을 찾으십시오";
    case RETURN_TO_ELIA:
        return L"아렌을 엘리아에게 데려가십시오";
    case QUEST_COMPLETE:
        return L"퀘스트 완료 - 호수 아래의 종";
    default:
        return L"";
    }
}

void DrawUI()
{
    const float left = -g_WindowWidth * 0.5f;
    const float top = g_WindowHeight * 0.5f;

    g_Renderer->DrawSolidRect(
        left + 250.0f, top - 48.0f, 0.0f, 470.0f, 68.0f, 0.025f, 0.035f, 0.045f, 0.83f);
    DrawGameText(left + 28.0f, top - 35.0f, L"호수 아래의 종", 0.84f, 0.70f, 0.42f);
    DrawGameText(left + 28.0f, top - 62.0f, ObjectiveText(), 0.93f, 0.91f, 0.80f);

    PlayerState::DrawBar(*g_Renderer,
                         left + 28,
                         top - 102,
                         float(g_PlayerHealth),
                         float(PlayerState::Get().stats.maxHealth),
                         0.72f,
                         0.16f,
                         0.19f,
                         L"체력");
    PlayerState::DrawBar(*g_Renderer,
                         left + 28,
                         top - 128,
                         PlayerState::Get().mana,
                         PlayerState::MaxMana,
                         0.16f,
                         0.37f,
                         0.80f,
                         L"마력");




    if (g_DialogueTimer > 0.0f)
    {
        g_Renderer->DrawSolidRect(0.0f,
                                  -g_WindowHeight * 0.5f + 78.0f,
                                  0.0f,
                                  g_WindowWidth * 0.78f,
                                  108.0f,
                                  0.02f,
                                  0.025f,
                                  0.035f,
                                  0.90f);
        DrawGameText(-g_WindowWidth * 0.34f,
                     -g_WindowHeight * 0.5f + 104.0f,
                     g_Speaker,
                     0.86f,
                     0.66f,
                     0.35f);
        DrawGameText(-g_WindowWidth * 0.34f,
                     -g_WindowHeight * 0.5f + 70.0f,
                     g_Dialogue,
                     0.93f,
                     0.92f,
                     0.85f);
    }

    std::wstring prompt;
    if (Distance(g_PlayerActor.GetWorldPosition(), g_EliaActor.GetWorldPosition()) < 1.35f ||
        (g_Quest == FIND_BOOT &&
         Distance(g_PlayerActor.GetWorldPosition(), g_BootActor.GetWorldPosition()) < 1.1f) ||
        (g_Quest == FIND_REEDS &&
         Distance(g_PlayerActor.GetWorldPosition(), g_ReedsActor.GetWorldPosition()) < 1.1f) ||
        (g_Quest == FIND_BOY &&
         Distance(g_PlayerActor.GetWorldPosition(), g_BoyActor.GetWorldPosition()) < 1.35f))
        prompt = L"[E] 상호작용";
    else
    {
        for (size_t i = 0; i < g_Npcs.size(); ++i)
            if (g_Npcs[i].IsActive() &&
                Distance(g_PlayerActor.GetWorldPosition(), g_Npcs[i].GetWorldPosition()) < 1.1f)
                prompt = L"[E] 대화";
    }
    if (!prompt.empty())
    {
        g_Renderer->DrawSolidRect(0.0f, -80.0f, 0.0f, 150.0f, 42.0f, 0.02f, 0.03f, 0.04f, 0.82f);
        DrawGameText(-52.0f, -86.0f, prompt, 0.96f, 0.78f, 0.32f);
    }

    DrawGameText(left + 25.0f,
                 -top + 46.0f,
                 L"WASD 도보 이동 · 미니맵으로 마을 확인 · F5 모니터",
                 0.78f,
                 0.72f,
                 0.54f);
    DrawGameText(left + 25.0f,
                 -top + 24.0f,
                 L"WASD 이동   E 상호작용   F·좌클릭 공격   SPACE 회피   R 재시작   ESC 종료",
                 0.63f,
                 0.68f,
                 0.67f);
}

void ConfigureMonsters()
{
    for (size_t i = 0; i < g_Monsters.size(); ++i)
    {
        Monster& monster = g_Monsters[i];
        monster.name = "MistCreature";
        monster.canOccupy = IsWalkable;
        monster.culling = [&monster]()
        {
            return IsVisible(Project(monster.GetWorldPosition()));
        };
        monster.onUpdate = [](Actor& actor, float dt)
        {
            UpdateMonster(static_cast<Monster&>(actor), dt);
        };
        monster.visibility = [&monster]()
        {
            return monster.alive;
        };
        monster.onRender = [](const Actor& actor, Renderer&)
        {
            DrawMonster(static_cast<const Monster&>(actor));
        };
    }
}

Actor& AddMarker(Actor& parent, Actor::VisibilityFunction visibility, float r, float g, float b)
{
    Actor& marker = g_Scene.Create<Actor>(parent);
    marker.name = "QuestMarker";
    marker.visibility = std::move(visibility);
    marker.SetDepthOffset(0.001f);
    marker.onRender = [r, g, b](const Actor& actor, Renderer&)
    {
        DrawMarker(actor.GetWorldPosition(), r, g, b);
    };
    return marker;
}

void ConfigureActors()
{
    Actor& terrain = g_Scene.Create<Actor>(g_Scene.Root());
    terrain.name = "Terrain";
    terrain.SetLayer(ActorLayer::Ground);
    terrain.onRender = [](const Actor&, Renderer&)
    {
        const Vec2 player = g_PlayerActor.GetWorldPosition();
        const int radius = int(std::ceil(g_WindowWidth / 108.0f + g_WindowHeight / 56.0f)) + 8;
        const int minX = (std::max)(WorldLayout::MinX, int(std::floor(player.x)) - radius);
        const int maxX = (std::min)(WorldLayout::MaxX, int(std::ceil(player.x)) + radius);
        const int minY = (std::max)(WorldLayout::MinY, int(std::floor(player.y)) - radius);
        const int maxY = (std::min)(WorldLayout::MaxY, int(std::ceil(player.y)) + radius);
        for (int y = minY; y <= maxY; ++y)
            for (int x = minX; x <= maxX; ++x)
            {
                DrawGroundTile(Vec2(float(x), float(y)));
                DrawGrassDetail(Vec2(float(x), float(y)));
            }
    };
    g_Wilderness.Configure(
        IsWalkable,
        [](Vec2 point)
        {
            return IsVisible(Project(point));
        },
        [](const Monster& monster)
        {
            DrawMonster(monster);
        },
        [](int baseDamage, Vec2 source)
        {
            if (!g_PlayerInTutorial || g_HitCooldown > 0 || g_PlayerHealth <= 0)
                return;
            g_PlayerHealth = (std::max)(
                0, g_PlayerHealth - (std::max)(1, baseDamage - PlayerState::Get().stats.defense));
            g_HitCooldown = 0.7f;
            g_PlayerActor.BeginHitReaction(source);
            g_AttackFlash = 0;
        },
        []()
        {
            return g_PlayerInTutorial;
        },
        g_Npcs);

    Actor& lake = g_LakeActor;
    lake.name = "LakeRipples";
    lake.SetLayer(ActorLayer::Ground);
    lake.SetDepthOffset(10000);
    lake.onRender = [](const Actor& actor, Renderer&)
    {
        DrawLakeEffects(actor.GetWorldPosition());
    };

    for (const VillageState& village : g_Society.villages)
    {
        Actor& sign = g_Scene.Create<Actor>(g_Scene.Root(), village.center);
        sign.name = "VillageSign";
        const std::wstring label = village.name;
        sign.onRender = [label](const Actor& actor, Renderer&)
        {
            const Vec2 screen = Project(actor.GetWorldPosition());
            DrawGameText(screen.x - 40, screen.y + 50, label, 0.96f, 0.82f, 0.50f);
        };
    }
    for (const VillageState& village : g_Society.villages)
    {
        auto fence = [](const Vec2& a, const Vec2& b)
        {
            Actor& rail = g_Scene.Create<Actor>(g_Scene.Root(), a);
            rail.name = "VillageFence";
            rail.onRender = [a, b](const Actor& actor, Renderer& renderer)
            {
                const Vec2 p = Project(actor.GetWorldPosition());

                if (!IsVisible(p, 180))
                    return;
                renderer.DrawResource("Fence_Straight_2m", p.x, p.y, 0.5f,
                                      0, 0, 1, a.x == b.x ? 1.570796f : 0);
            };
        };
        for (int t = -17; t < 17; ++t)
        {
            // Leave wide gates where the main roads cross the perimeter.
            if (std::abs(t) < 3)
                continue;
            for (int side : {-1, 1})
            {
                fence(Vec2(village.center.x + t, village.center.y + side * 17),
                      Vec2(village.center.x + t + 1, village.center.y + side * 17));
                fence(Vec2(village.center.x + side * 17, village.center.y + t),
                      Vec2(village.center.x + side * 17, village.center.y + t + 1));
            }
        }
        for (int t = 0; t < 6; ++t)
        {
            fence(Vec2(village.center.x + 3 + t, village.center.y + 13),
                  Vec2(village.center.x + 4 + t, village.center.y + 13));
            fence(Vec2(village.center.x + 3 + t, village.center.y + 16),
                  Vec2(village.center.x + 4 + t, village.center.y + 16));
        }
        for (int t = 13; t < 16; ++t)
            for (int x : {3, 9})
                fence(Vec2(village.center.x + x, village.center.y + t),
                      Vec2(village.center.x + x, village.center.y + t + 1));
        for (int i = 0; i < 3; ++i)
        {
            Actor& livestock = g_Scene.Create<Actor>(
                g_Scene.Root(), Vec2(village.center.x + 4 + i * 1.5f, village.center.y + 14.5f));
            livestock.name = "NeutralLivestock";
            livestock.onRender = [i](const Actor& actor, Renderer& renderer)
            {
                const Vec2 p = Project(actor.GetWorldPosition());
                if (IsVisible(p))
                    renderer.DrawResource("Deer", p.x, p.y, 0.55f, g_GameTime + float(i), float(i));
            };
        }
        for (int x = -8; x < -2; ++x)
            for (int y = 13; y < 16; ++y)
            {
                Actor& crop = g_Scene.Create<Actor>(
                    g_Scene.Root(), Vec2(village.center.x + x, village.center.y + y));
                crop.name = "FarmCrop";
                crop.onRender = [x](const Actor& actor, Renderer& renderer)
                {
                    const Vec2 p = Project(actor.GetWorldPosition());
                    if (!IsVisible(p))
                        return;
                    const char* model = x < -6 ? "Farm_Cabbage_2x3m"
                                      : x < -4 ? "Farm_Empty_2x3m"
                                               : "Farm_Carrot_2x3m";
                    renderer.DrawResource(model, p.x, p.y, 0.45f);
                };
            }
    }
    for (size_t i = 0; i < g_Houses.size(); ++i)
    {
        g_Houses[i].name = "House";
        g_Houses[i].culling = [i]()
        {
            return IsVisible(Project(g_Houses[i].GetWorldPosition()));
        };
        g_Houses[i].onRender = [i](const Actor& actor, Renderer&)
        {
            DrawHouse(actor.GetWorldPosition(), static_cast<int>(i));
        };
    }
    for (size_t i = 0; i < g_Trees.size(); ++i)
    {
        g_Trees[i].name = "Tree";
        g_Trees[i].culling = [i]()
        {
            return IsVisible(Project(g_Trees[i].GetWorldPosition()), 180);
        };
        g_Trees[i].onRender = [i](const Actor& actor, Renderer&)
        {
            DrawTree(actor.GetWorldPosition(), static_cast<int>(i));
        };
    }
    for (size_t i = 0; i < g_Lanterns.size(); ++i)
    {
        g_Lanterns[i].name = "Lantern";
        g_Lanterns[i].onRender = [i](const Actor& actor, Renderer& renderer)
        {
            Vec2 position = actor.GetWorldPosition();
            DrawLantern(position);
            Vec2 screen = Project(position);
            int slot = 0;
            for (size_t previous = 0; previous < i; ++previous)
                if (IsVisible(Project(g_Lanterns[previous].GetWorldPosition())))
                    ++slot;
            if (IsVisible(screen) && slot < 16)
                renderer.SetLight(slot, screen.x, screen.y + 67, 190);
        };
    }
    for (size_t i = 0; i < g_Npcs.size(); ++i)
    {
        g_Npcs[i].name = "Resident";
        g_Npcs[i].canOccupy = IsWalkable;
        g_Npcs[i].culling = [i]()
        {
            return IsVisible(Project(g_Npcs[i].GetWorldPosition()));
        };
        g_Npcs[i].onUpdate = [i](Actor& actor, float dt)
        {
            Npc& npc = static_cast<Npc&>(actor);
            const Vec2 before = actor.GetWorldPosition();
            UpdateNpc(npc, dt);
            const Vec2 after = actor.GetWorldPosition();
            if (Distance(before, after) > 0.0001f)
                npc.modelDirection = ModelDirection(Vec2(after.x - before.x, after.y - before.y),
                                                    npc.modelDirection, dt);
        };
        g_Npcs[i].onRender = [i](const Actor& actor, Renderer&)
        {
            const Npc& npc = static_cast<const Npc&>(actor);
            const NpcWander& motion = npc.wander;
            DrawCharacter(actor.GetWorldPosition(),
                          npc.r,
                          npc.g,
                          npc.b,
                          false,
                          motion.moving ? 1.0f : 0.0f,
                          motion.phase,
                          npc.modelDirection);
            const Vec2 label = Project(actor.GetWorldPosition());

            const std::wstring& job = g_Society.JobName(npc);
            g_Renderer->DrawText(label.x - float(npc.displayName.size()) * 9.0f,
                                label.y + 118, npc.displayName, 0.96f, 0.94f, 0.90f);
            g_Renderer->DrawText(label.x - float(job.size()) * 9.0f,
                                label.y + 96, job, 1.0f, 0.85f, 0.20f);
        };
    }
    for (size_t i = 0; i < g_Animals.size(); ++i)
    {
        Animal& animal = g_Animals[i];
        animal.name = "WildAnimal";
        animal.canOccupy = IsWalkable;
        animal.culling = [&animal]()
        {
            return IsVisible(Project(animal.GetWorldPosition()));
        };
        animal.onUpdate = [](Actor& actor, float dt)
        {
            UpdateAnimal(static_cast<Animal&>(actor), dt);
        };
        animal.visibility = [&animal]()
        {
            return animal.alive;
        };
        animal.onRender = [](const Actor& actor, Renderer&)
        {
            DrawAnimal(static_cast<const Animal&>(actor));
        };
    }
    g_PlayerActor.name = "Player";
    g_PlayerActor.canOccupy = IsWalkable;
    g_PlayerActor.onRender = [](const Actor& actor, Renderer&)
    {
        DrawCharacter(actor.GetWorldPosition(), 0.18f, 0.32f, 0.52f, true);
    };
    Actor& sword = g_Scene.Create<Actor>(g_PlayerActor);
    sword.name = "WorldPlayerSword";
    sword.SetDepthOffset(0.001f);
    sword.onRender = [](const Actor& actor, Renderer& renderer)
    {
        SwordCombat::Draw(renderer,
                          actor.GetWorldPosition(),
                          g_AttackFlash > 0 ? g_AttackFacing : g_Facing,
                          g_AttackFlash,
                          Project);
    };
    g_EliaActor.name = "Elia";
    g_EliaActor.onRender = [](const Actor& actor, Renderer&)
    {
        DrawCharacter(actor.GetWorldPosition(), 0.55f, 0.20f, 0.22f, false);
    };
    AddMarker(
        g_EliaActor,
        []()
        {
            return g_Quest == MEET_ELIA || g_Quest == RETURN_TO_ELIA;
        },
        0.95f,
        0.72f,
        0.18f);
    g_BoyActor.name = "Boy";
    g_BoyActor.visibility = []()
    {
        return g_Quest == FIND_BOY || g_Quest == RETURN_TO_ELIA || g_Quest == QUEST_COMPLETE;
    };
    g_BoyActor.onRender = [](const Actor& actor, Renderer&)
    {
        DrawCharacter(actor.GetWorldPosition(), 0.25f, 0.42f, 0.46f, false);
    };
    AddMarker(
        g_BoyActor,
        []()
        {
            return g_Quest == FIND_BOY;
        },
        0.95f,
        0.72f,
        0.18f);
    g_BootActor.name = "BootClue";
    g_BootActor.visibility = []()
    {
        return g_Quest == FIND_BOOT;
    };
    g_BootActor.onRender = [](const Actor& actor, Renderer& renderer)
    {
        Vec2 p = Project(actor.GetWorldPosition());
        renderer.DrawResource("Boot_Clue", p.x, p.y, 1);
    };
    AddMarker(
        g_BootActor,
        []()
        {
            return true;
        },
        0.60f,
        0.80f,
        0.84f);
    g_ReedsActor.name = "ReedsClue";
    g_ReedsActor.visibility = []()
    {
        return g_Quest == FIND_REEDS;
    };
    g_ReedsActor.onRender = [](const Actor& actor, Renderer& renderer)
    {
        Vec2 p = Project(actor.GetWorldPosition());
        renderer.DrawResource("Reeds_Black", p.x, p.y, 0.8f);
    };
    AddMarker(
        g_ReedsActor,
        []()
        {
            return true;
        },
        0.60f,
        0.80f,
        0.84f);

    Actor& veil = g_Scene.Create<Actor>(g_Scene.Root());
    Actor& minimap = g_Scene.Create<Actor>(g_Scene.Root());
    minimap.name = "WorldMinimap";
    minimap.SetLayer(ActorLayer::UI);
    minimap.onRender = [](const Actor&, Renderer& renderer)
    {
        const float size = 174.0f;
        const float left = g_WindowWidth * 0.5f - size - 16;
        const float bottom = g_WindowHeight * 0.5f - size - 85;
        renderer.DrawSolidRect(left - 5, bottom - 5, 0, size + 10, size + 10,
                               0.025f, 0.04f, 0.035f, 0.94f);
        auto point = [left, bottom, size](Vec2 world)
        {
            return Vec2(left + (world.x - WorldLayout::MinX) / WorldLayout::Width * size,
                        bottom + (world.y - WorldLayout::MinY) / WorldLayout::Height * size);
        };
        for (const VillageState& village : g_Society.villages)
        {
            const Vec2 p = point(village.center);
            renderer.DrawCircle(p.x, p.y, 0, 17, 17, 0.45f, 0.58f, 0.30f, 0.7f);
        }
        for (const Npc& npc : g_Npcs)
        {
            if (!npc.IsActive() || npc.health <= 0)
                continue;
            const Vec2 p = point(npc.GetWorldPosition());
            renderer.DrawCircle(p.x, p.y, 0, 3, 3, 0.90f, 0.78f, 0.36f, 1);
        }
        const Vec2 player = point(g_PlayerActor.GetWorldPosition());
        renderer.DrawCircle(player.x, player.y, 0, 7, 7, 0.30f, 0.85f, 1, 1);
        DrawGameText(left, bottom - 23, L"세계 지도 · 파랑 나 / 노랑 주민", 0.9f, 0.9f, 0.8f);
    };
    veil.name = "Atmosphere";
    veil.SetLayer(ActorLayer::Overlay);
    veil.onRender = [](const Actor&, Renderer& renderer)
    {
        renderer.DrawSolidRect(
            0, 0, 0, float(g_WindowWidth), float(g_WindowHeight), 0.06f, 0.10f, 0.13f, 0.07f);
    };
    Actor& hud = g_Scene.Create<Actor>(g_Scene.Root());
    hud.name = "TutorialHUD";
    hud.SetLayer(ActorLayer::UI);
    hud.onRender = [](const Actor&, Renderer&)
    {
        DrawUI();
    };

    g_Scene.Root().onUpdate = [](Actor&, float deltaTime)
    {
        Update(deltaTime);
    };
}
} // namespace

namespace TutorialScene
{
void Initialize(Renderer& renderer, int width, int height)
{
    g_Renderer = &renderer;
    Resize(width, height);
    InitializeWorld();
}

void TickSociety(float deltaTime)
{
    g_PlayerInTutorial = false;
    g_Society.Update(deltaTime, g_Npcs);
    g_Scene.UpdateSubtree(g_Npcs.GroupId(), deltaTime);
    g_Wilderness.UpdateBackground(deltaTime);
}

bool PrepareNavigation()
{
    return g_Society.BuildNavigationStep();
}

float NavigationProgress()
{
    return g_Society.NavigationProgress();
}

bool EnterVillage(int village)
{
    if (!PlacePlayerInVillage(village))
        return false;
    g_PlayerInTutorial = true;
    ShowDialogue(L"마을 이동", g_Society.villages[village].name + L"에 도착했습니다.", 3.0f);
    return true;
}

void Shutdown()
{
    g_Renderer = nullptr;
}

void Tick(float deltaTime)
{
    PROFILE_SCOPE("tutorial.Tick");
    g_Scene.Update(deltaTime);
}

void Render()
{
    PROFILE_SCOPE("tutorial.Render");
    g_Renderer->BeginScene(0.025f, 0.055f, 0.065f, 1);
    for (int i = 0; i < 16; ++i)
        g_Renderer->SetLight(i, 0, 0, 0);
    g_Scene.Render(*g_Renderer, ActorLayer::Ground, ActorLayer::Overlay);
    g_Renderer->EndScene(g_GameTime);
    g_Scene.Render(*g_Renderer, ActorLayer::UI, ActorLayer::UI);
}

void Resize(int width, int height)
{
    g_WindowWidth = width > 1 ? width : 1;
    g_WindowHeight = height > 1 ? height : 1;
    if (g_Renderer)
        g_Renderer->SetViewport(g_WindowWidth, g_WindowHeight);
}

void KeyDown(unsigned char key)
{
    key = static_cast<unsigned char>(std::tolower(key));
    g_Keys[key] = true;
    if (key == 'e')
        Interact();
    else if (key == 'f')
        Attack();
    else if (key == ' ')
        Dodge();
    else if (key == 'r')
        ResetGame();
}

void RequestAttack(int mouseX, int mouseY)
{
    const Vec2 aim = SwordCombat::FacingFromCursor(mouseX,
                                                   mouseY,
                                                   g_WindowWidth,
                                                   g_WindowHeight,
                                                   Project(g_PlayerActor.GetWorldPosition()),
                                                   27,
                                                   14,
                                                   g_Facing);
    const bool accepted = Attack(&aim);
    SwordCombat::LogMouseAttack("village", mouseX, mouseY, aim, accepted);
}

void KeyUp(unsigned char key)
{
    g_Keys[static_cast<unsigned char>(std::tolower(key))] = false;
}

SceneGraph& Graph()
{
    return g_Scene;
}

MonitorScene CaptureMonitor()
{
    PROFILE_SCOPE("monitor.capture_tutorial");
    MonitorScene scene;
    scene.id = "tutorial";
    scene.name = L"다섯 마을·교역로·숲·호수";
    scene.objective = ObjectiveText();
    scene.backgroundSimulation = true;
    for (int v = 0; v < WorldLayout::VillageCount; ++v)
    {
        const VillageState& state = g_Society.villages[v];
        MonitorSettlement village;
        village.id = state.id;
        village.name = state.name;
        village.chaos = state.chaos;
        village.residentDeaths = state.deaths;
        village.residentAssaults = state.assaults;
        village.treasury = state.treasury;
        village.food = state.food;
        village.trades = state.trades;
        village.rumorDeliveries = state.rumorDeliveries;
        village.hasMoodStatistics = true;
        village.moodStatistics = g_Society.Statistics(v, g_Npcs);
        if (v == 0)
        {
            ++village.moodStatistics.calm;
            if (g_Quest >= FIND_BOY)
                ++village.moodStatistics.calm;
            else
                ++village.moodStatistics.unobserved;
        }
        village.stateSource = "autonomous_society";
        village.mood = state.chaos >= 60   ? L"극심한 혼란"
                       : state.chaos >= 30 ? L"공포·혼란"
                       : state.chaos > 0   ? L"동요·경계"
                                           : L"일과 교류";
        village.disposition = state.chaos >= 60   ? L"플레이어 적대·공포"
                              : state.chaos >= 30 ? L"플레이어 불신"
                              : state.chaos > 0   ? L"플레이어 경계"
                                                  : L"중립";
        for (int id : state.rumors)
            village.rumors.push_back(g_Society.rumors[id].text);
        scene.settlements.push_back(village);
    }
    for (const Npc& npc : g_Npcs)
    {
        MonitorEntity entity = DescribeMonitorActor(npc,
                                                    scene.id,
                                                    npc.displayName,
                                                    "npc",
                                                    npc.health <= 0       ? L"사망"
                                                    : npc.IsKnockedBack() ? L"피격·넉백"
                                                                          : npc.activity);
        entity.health = npc.health;
        entity.maxHealth = npc.maxHealth;
        entity.coins = npc.coins;
        entity.attackPower = npc.attackPower;
        entity.defense = npc.defense;
        entity.cargo = npc.cargo;
        entity.destination = g_Society.villages[npc.destinationVillage].name;
        for (int id : npc.knownRumors)
            entity.rumors.push_back(g_Society.rumors[id].text);
        entity.alive = npc.health > 0;
        entity.present = entity.alive;
        entity.settlement = g_Society.villages[npc.village].id;
        entity.role = g_Society.JobName(npc);
        entity.personality = g_Society.PersonalityName(npc);
        scene.entities.push_back(entity);
    }
    MonitorEntity elia =
        DescribeMonitorActor(g_EliaActor,
                             scene.id,
                             L"엘리아",
                             "npc",
                             g_Quest == QUEST_COMPLETE ? L"구출 완료·대기" : L"동생을 기다리는 중");
    elia.settlement = g_Society.villages[0].id;
    elia.coins = g_EliaActor.coins;
    elia.health = g_EliaActor.health;
    elia.maxHealth = g_EliaActor.maxHealth;
    elia.attackPower = g_EliaActor.attackPower;
    elia.defense = g_EliaActor.defense;
    elia.role = L"주요 퀘스트 NPC";
    elia.personality = g_Society.PersonalityName(g_EliaActor);
    scene.entities.push_back(elia);
    MonitorEntity boy =
        DescribeMonitorActor(g_BoyActor,
                             scene.id,
                             L"아렌",
                             "npc",
                             g_Quest == QUEST_COMPLETE
                                 ? L"귀환 완료"
                                 : (g_Quest == RETURN_TO_ELIA
                                        ? L"플레이어 동행"
                                        : (g_Quest == FIND_BOY ? L"호숫가 대기" : L"실종·미발견")));
    boy.settlement = g_Society.villages[0].id;
    boy.coins = g_BoyActor.coins;
    boy.health = g_BoyActor.health;
    boy.maxHealth = g_BoyActor.maxHealth;
    boy.attackPower = g_BoyActor.attackPower;
    boy.defense = g_BoyActor.defense;
    boy.role = L"구출 대상";
    boy.personality = g_Society.PersonalityName(g_BoyActor);
    boy.present = g_Quest >= FIND_BOY;
    scene.entities.push_back(boy);
    MonitorEntity player = DescribeMonitorActor(
        g_PlayerActor,
        scene.id,
        L"플레이어",
        "player",
        g_PlayerActor.IsKnockedBack()
            ? L"넉백"
            : (g_AttackFlash > 0 ? L"공격" : (g_PlayerMoving ? L"이동" : L"대기")));
    player.health = g_PlayerHealth;
    player.maxHealth = PlayerState::Get().stats.maxHealth;
    player.mana = PlayerState::Get().mana;
    player.maxMana = PlayerState::MaxMana;
    scene.entities.push_back(player);
    for (const Monster& monster : g_Monsters)
    {
        MonitorEntity entity = DescribeMonitorActor(
            monster,
            scene.id,
            L"안개 생물",
            "monster",
            !monster.alive
                ? L"사망"
                : (monster.IsKnockedBack() ? L"넉백"
                                           : (g_Quest == DEFEAT_CREATURES ? L"추격" : L"대기")));
        entity.health = (std::max)(0, monster.health);
        entity.maxHealth = 32;
        entity.alive = monster.alive;
        entity.present = monster.alive;
        scene.entities.push_back(entity);
    }
    g_Wilderness.Capture(scene);
    for (const Animal& animal : g_Animals)
    {
        MonitorEntity entity = DescribeMonitorActor(
            animal,
            scene.id,
            animal.kind == Animal::DEER ? L"사슴"
                                        : (animal.kind == Animal::WOLF ? L"늑대" : L"멧돼지"),
            "wildlife",
            !animal.alive ? L"사망" : (animal.IsKnockedBack() ? L"넉백" : L"활동"));
        entity.health = (std::max)(0, animal.health);
        entity.maxHealth =
            animal.kind == Animal::BOAR ? 60 : (animal.kind == Animal::WOLF ? 55 : 30);
        entity.alive = animal.alive;
        entity.present = animal.alive;
        scene.entities.push_back(entity);
    }
    return scene;
}
} // namespace TutorialScene
