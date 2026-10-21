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
#include "Dependencies\freeglut.h"
#include "Renderer.h"
#include "Profiler.h"
#include "WorldMonitor.h"
#include "TutorialActors.h"
#include "VillageSociety.h"
#include "PlayerState.h"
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
    hashWord(3);
    hashWord(static_cast<std::uint32_t>(houses.size()));
    for (Vec2 point : houses)
        hashPosition(point);
    hashWord(static_cast<std::uint32_t>(trees.size()));
    for (Vec2 point : trees)
        hashPosition(point);
    hashPosition(lake);
    hashWord(lakeActive ? 1 : 0);
    g_Society.Reset(
        g_Npcs,
        [houses, trees, lake, lakeActive](const Vec2& p)
        {
            if (p.x < -28 || p.x > 32 || p.y < -25 || p.y > 33)
                return false;
            const float dx = (p.x - lake.x) / 3.5f, dy = (p.y - lake.y) / 2.6f;
            if (lakeActive && dx * dx + dy * dy < 0.72f)
                return false;
            for (Vec2 house : houses)
                if (std::fabs(p.x - house.x) < 1.15f && std::fabs(p.y - house.y) < 0.95f)
                    return false;
            for (Vec2 tree : trees)
            {
                const float x = p.x - tree.x, y = p.y - tree.y;
                if (x * x + y * y < 0.46f * 0.46f)
                    return false;
            }
            return true;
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
        const Vec2 center = g_Society.villages[(i / 8) % 3].center;
        g_Npcs[i].wander.home =
            Vec2(center.x + float(i % 4) - 1.5f, center.y + (i % 8 < 4 ? -1.5f : 1.5f));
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

const RoadSegment kRoads[] = {{Vec2(-22, -1), Vec2(4, -1)},
                              {Vec2(-5, -18), Vec2(-5, 16)},
                              {Vec2(-17, -10), Vec2(-17, 11)},
                              {Vec2(-22, 10), Vec2(1, 10)},
                              {Vec2(-18, -10), Vec2(1, -10)},
                              {Vec2(0, -1), Vec2(7, 6)},
                              {Vec2(7, 6), Vec2(9, 7.2f)},
                              {Vec2(4, -1), Vec2(21, -14)},
                              {Vec2(17, -14), Vec2(25, -14)},
                              {Vec2(-5, 16), Vec2(-5, 25)},
                              {Vec2(-5, 25), Vec2(24, 25)},
                              {Vec2(21, -14), Vec2(28, -14)},
                              {Vec2(28, -14), Vec2(28, 25)},
                              {Vec2(28, 25), Vec2(20, 25)}};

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
    g_Npcs.Emplace(Vec2(-4.5f, -3.0f),
                   0.38f,
                   0.48f,
                   0.56f,
                   L"경비병 토마스",
                   L"민원은 촌장에게, 괴물은 나에게. 세금은... 더 무서운 곳에 내시오.",
                   0.1f);
    g_Npcs.Emplace(Vec2(-2.5f, 0.4f),
                   0.55f,
                   0.30f,
                   0.20f,
                   L"대장장이",
                   L"호수 안개는 좋은 쇠를 녹슬게 하지. 쇠를 낭비하는 건 뭐든 싫어.",
                   0.7f);
    g_Npcs.Emplace(Vec2(-4.0f, 1.6f),
                   0.44f,
                   0.30f,
                   0.18f,
                   L"잡화상",
                   L"세상이 끝난다고? 그럼 등불을 두 개 사시오. 둘 다 필요할 테니.",
                   1.3f);
    g_Npcs.Emplace(Vec2(1.4f, -2.0f),
                   0.50f,
                   0.46f,
                   0.34f,
                   L"노인 로완",
                   L"옛날엔 호수에 종이 있었지. 아니, 종 안에 호수가 있었나.",
                   1.9f);
    g_Npcs.Emplace(Vec2(2.0f, 0.8f),
                   0.34f,
                   0.48f,
                   0.36f,
                   L"약초상",
                   L"검은 갈대는 약초가 아니야. 바구니를 물거든.",
                   2.4f);
    g_Npcs.Emplace(Vec2(-3.0f, -2.0f),
                   0.48f,
                   0.38f,
                   0.52f,
                   L"주민",
                   L"따뜻한 불이 있다는 건 오늘이 아직 우리 것이라는 뜻이지.",
                   2.9f);
    g_Npcs.Emplace(Vec2(-1.0f, 1.8f),
                   0.42f,
                   0.42f,
                   0.50f,
                   L"방앗간 주인",
                   L"밀가루가 좀 회색이지만 빵에서는 귀신 맛이 아주 조금만 나요.",
                   3.4f);
    g_Npcs.Emplace(Vec2(1.2f, 2.0f),
                   0.52f,
                   0.38f,
                   0.28f,
                   L"어부",
                   L"일주일째 입질이 없어. 대신 누가 낚싯바늘을 자꾸 돌려줘.",
                   4.1f);
    g_Npcs.Emplace(Vec2(-5.8f, 0.3f),
                   0.38f,
                   0.44f,
                   0.30f,
                   L"농부",
                   L"봄은 올 거요. 늘 그렇게 고집을 부렸으니까.",
                   4.7f);
    g_Npcs.Emplace(Vec2(-7.0f, -0.4f),
                   0.45f,
                   0.35f,
                   0.25f,
                   L"목수",
                   L"집은 삐걱거려도 괜찮소. 대답만 하지 않으면 돼.",
                   5.2f);
    g_Npcs.Emplace(Vec2(-5.5f, 2.5f),
                   0.32f,
                   0.38f,
                   0.50f,
                   L"순찰병",
                   L"밤에는 숲에 가지 마시오. 낮에도 별로 권하고 싶진 않지만.",
                   5.8f);
    g_Npcs.Emplace(Vec2(-2.0f, -3.6f),
                   0.50f,
                   0.42f,
                   0.30f,
                   L"빵집 주인",
                   L"오늘 빵은 안 탔어요. 연기 나는 건 굴뚝 쪽일 겁니다. 아마도.",
                   6.3f);
    g_Npcs.Emplace(Vec2(0.8f, -3.7f),
                   0.38f,
                   0.30f,
                   0.46f,
                   L"재봉사",
                   L"검은 실이 밤마다 길어져요. 잘라 놓으면 삐친 것처럼 꼬이고요.",
                   6.8f);
    g_Npcs.Emplace(Vec2(2.8f, -0.8f),
                   0.35f,
                   0.45f,
                   0.42f,
                   L"수도사",
                   L"두려움은 죄가 아닙니다. 두려움 때문에 남을 버리는 것이 죄이지요.",
                   7.4f);
    g_Npcs.Emplace(Vec2(3.5f, 1.8f),
                   0.55f,
                   0.38f,
                   0.24f,
                   L"나무꾼",
                   L"숲의 나무를 세어 봤소. 돌아올 때마다 한 그루씩 늘더군.",
                   7.9f);
    g_Npcs.Emplace(Vec2(-7.5f, -3.5f),
                   0.40f,
                   0.48f,
                   0.33f,
                   L"양치기",
                   L"양 세 마리가 없어졌고 네 마리가 돌아왔소. 어느 놈이 남의 양인지 원.",
                   8.5f);
    g_Npcs.Emplace(Vec2(-0.2f, 3.0f),
                   0.48f,
                   0.34f,
                   0.40f,
                   L"주점 주인",
                   L"종말이 오기 전에 외상값부터 갚으시오. 순서라는 게 있으니까.",
                   9.0f);
    g_Npcs.Emplace(Vec2(3.8f, -2.8f),
                   0.38f,
                   0.42f,
                   0.52f,
                   L"여행자",
                   L"이 마을 지도 말인데, 호수가 어제보다 가까워진 것 같소.",
                   9.5f);
    g_Npcs.Emplace(Vec2(-6.2f, 4.2f),
                   0.48f,
                   0.42f,
                   0.34f,
                   L"석공",
                   L"성당 돌에는 글자가 있어. 해가 지면 안쪽으로 파고들지만.",
                   10.1f);
    g_Npcs.Emplace(Vec2(4.2f, 0.2f),
                   0.52f,
                   0.44f,
                   0.30f,
                   L"우편 배달부",
                   L"받는 이가 백 년 전에 죽었어도 편지는 배달해야지.",
                   10.7f);
    g_Npcs.Emplace(Vec2(-3.8f, 4.6f),
                   0.36f,
                   0.48f,
                   0.45f,
                   L"치료사",
                   L"상처는 꿰맬 수 있어요. 기억은 아직 방법을 찾는 중이고요.",
                   11.2f);
    g_Npcs.Emplace(Vec2(5.0f, 2.8f),
                   0.46f,
                   0.36f,
                   0.28f,
                   L"사냥꾼",
                   L"늑대는 눈을 마주치면 달아나지. 요즘 것들은 웃더군.",
                   11.8f);
    g_Npcs.Emplace(Vec2(-8.0f, 1.8f),
                   0.42f,
                   0.32f,
                   0.48f,
                   L"견습 학자",
                   L"금서가 아니에요. 도서관이 지나치게 소심한 겁니다.",
                   12.4f);
    g_Npcs.Emplace(Vec2(1.8f, -4.8f),
                   0.45f,
                   0.48f,
                   0.32f,
                   L"우물지기",
                   L"동전은 던지지 마시오. 밑에서 자꾸 거슬러 주니까.",
                   12.9f);

    g_Houses.clear();
    g_Lanterns.clear();
    for (const VillageState& village : g_Society.villages)
    {
        for (int side : {-1, 1})
            for (int row : {-1, 1})
                g_Houses.Emplace(
                    Vec2(village.center.x + side * 4.0f, village.center.y + row * 4.0f));
        g_Lanterns.Emplace(Vec2(village.center.x - 3, village.center.y));
        g_Lanterns.Emplace(Vec2(village.center.x + 3, village.center.y));
    }
    g_Lanterns.Emplace(Vec2(-1, -1));
    g_Lanterns.Emplace(Vec2(6, 5));
    for (size_t i = 0; i < g_Npcs.size(); ++i)
    {
        const Vec2 center = g_Society.villages[(i / 8) % 3].center;
        const Vec2 home(center.x + float(i % 4) - 1.5f, center.y + (i % 8 < 4 ? -1.5f : 1.5f));
        g_Npcs[i].SetWorldPosition(home);
        g_Npcs[i].wander = {home, home, 1.0f, 0.0f, false};
    }

    g_Trees.clear();
    // Distributed stands with road clearances and open gaps, not a central ring.
    for (int y = -24; y <= 32; y += 2)
        for (int x = -27; x <= 31; x += 2)
        {
            unsigned int h = static_cast<unsigned int>((x + 40) * 73856093u) ^
                             static_cast<unsigned int>((y + 40) * 19349663u);
            if (h % 100 > 65)
                continue;
            Vec2 p(x + float(h % 13) * 0.09f, y + float((h >> 8) % 11) * 0.09f);
            bool square = false;
            for (const VillageState& village : g_Society.villages)
                if (Distance(p, village.center) < 7.0f)
                    square = true;
            if (square || RoadDistance(p) < 2.0f || Distance(p, Vec2(10.4f, 8.8f)) < 5.5f)
                continue;
            bool village = p.x > -24 && p.x < 3 && p.y > -17 && p.y < 17;
            if (village && h % 11 != 0)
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
    if (position.x < -28.0f || position.x > 32.0f || position.y < -25.0f || position.y > 33.0f)
        return false;
    if (InsideLake(position))
        return false;

    for (size_t i = 0; i < g_Houses.size(); ++i)
    {
        if (g_Houses[i].IsActive() &&
            std::fabs(position.x - g_Houses[i].GetWorldPosition().x) < 1.15f &&
            std::fabs(position.y - g_Houses[i].GetWorldPosition().y) < 0.95f)
            return false;
    }
    for (size_t i = 0; i < g_Trees.size(); ++i)
    {
        if (g_Trees[i].IsActive() && Distance(position, g_Trees[i].GetWorldPosition()) < 0.46f)
            return false;
    }
    return true;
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

void Attack()
{
    if (!g_PlayerActor.IsActive() || g_PlayerActor.IsKnockedBack())
        return;
    if (g_AttackFlash > 0.0f || PlayerState::Get().mana < PlayerState::AttackManaCost)
        return;
    PlayerState::Get().mana -= PlayerState::AttackManaCost;
    PlayerState::Get().manaDelay = PlayerState::ManaRecoveryDelay;
    g_AttackFlash = 0.5f;
    const int attackPower = PlayerState::Get().stats.attack + PlayerState::Get().weaponBonus;

    // Quest actors (Elia and Aren) are deliberately excluded from damage targets.
    for (size_t residentIndex = 0; residentIndex < g_Npcs.size(); ++residentIndex)
    {
        Npc& npc = g_Npcs[residentIndex];
        if (!npc.IsActive() || npc.health <= 0)
            continue;

        const Vec2 origin = g_PlayerActor.GetWorldPosition();
        const Vec2 position = npc.GetWorldPosition();
        const Vec2 toward(position.x - origin.x, position.y - origin.y);
        if (Distance(origin, position) >= 1.4f ||
            toward.x * g_Facing.x + toward.y * g_Facing.y <= -0.2f)
            continue;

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
        const Vec2 toward(monster.GetWorldPosition().x - g_PlayerActor.GetWorldPosition().x,
                          monster.GetWorldPosition().y - g_PlayerActor.GetWorldPosition().y);
        const float facingDot = toward.x * g_Facing.x + toward.y * g_Facing.y;
        if (Distance(g_PlayerActor.GetWorldPosition(), monster.GetWorldPosition()) < 1.35f &&
            facingDot > -0.2f)
        {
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
        const float facingDot = toward.x * g_Facing.x + toward.y * g_Facing.y;
        if (Distance(g_PlayerActor.GetWorldPosition(), animal.GetWorldPosition()) < 1.4f &&
            facingDot > -0.2f)
        {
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

void UpdateNpc(Npc& npc, float dt)
{
    if (!npc.IsActive())
        return;
    NpcWander& state = npc.wander;
    npc.panicTime = (std::max)(0.0f, npc.panicTime - dt);
    if (npc.IsKnockedBack())
    {
        state.moving = false;
        return;
    }
    const Vec2 position = npc.GetWorldPosition();
    const Vec2 player = g_PlayerActor.GetWorldPosition();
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
    if (g_AttackFlash > 0.0f)
        g_AttackFlash -= deltaTime;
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
        const float speed = 3.0f;
        TryMove(Vec2(movement.x * speed * deltaTime, movement.y * speed * deltaTime));
    }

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

    g_Renderer->DrawDiamond(screen.x, screen.y, 0.0f, 56.0f, 30.0f, r, g, b, 1.0f);

    const int materialHash = std::abs(x * 19 + y * 31);
    if (isVillage)
    {

        // Four inset cobbles per tile leave continuous dark mortar seams.
        for (int u = 0; u < 2; ++u)
            for (int v = 0; v < 2; ++v)
            {
                Vec2 stone =
                    Project(Vec2(world.x + (u - 0.5f) * 0.48f, world.y + (v - 0.5f) * 0.48f));
                float shade = 0.035f * float((materialHash + u + v) % 3);
                g_Renderer->DrawDiamond(
                    stone.x, stone.y, 0, 24, 12, 0.52f + shade, 0.47f + shade, 0.37f + shade, 1);
            }
    }
    else if (!isLake && materialHash % 7 == 0)
    {
        g_Renderer->DrawSolidRect(screen.x + (materialHash % 9) - 4.0f,
                                  screen.y + 3.0f,
                                  0.0f,
                                  2.0f,
                                  9.0f,
                                  0.24f,
                                  0.34f,
                                  0.20f,
                                  0.58f);
    }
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
    if (!IsVisible(p))
        return;
    const float warm = 0.06f * (index % 2);
    // Layered soft shadow cast by the building.
    g_Renderer->DrawDiamond(
        p.x + 20.0f, p.y - 2.0f, 0.0f, 145.0f, 34.0f, 0.01f, 0.012f, 0.015f, 0.18f);
    g_Renderer->DrawDiamond(p.x + 15.0f, p.y, 0.0f, 125.0f, 28.0f, 0.01f, 0.012f, 0.015f, 0.26f);
    // Plaster and stone wall material.
    g_Renderer->DrawSolidRect(
        p.x, p.y + 34.0f, 0.0f, 96.0f, 68.0f, 0.34f + warm, 0.29f, 0.22f, 1.0f);
    for (int row = 0; row < 4; ++row)
    {
        for (int column = 0; column < 5; ++column)
        {
            const float offset = (row % 2) * 8.0f;
            g_Renderer->DrawSolidRect(p.x - 37.0f + column * 18.0f + offset,
                                      p.y + 10.0f + row * 13.0f,
                                      0.0f,
                                      14.0f,
                                      3.0f,
                                      0.22f,
                                      0.20f,
                                      0.17f,
                                      0.42f);
        }
    }
    // Dark timber frame.
    g_Renderer->DrawSolidRect(
        p.x - 43.0f, p.y + 35.0f, 0.0f, 7.0f, 66.0f, 0.14f, 0.075f, 0.04f, 1.0f);
    g_Renderer->DrawSolidRect(
        p.x + 43.0f, p.y + 35.0f, 0.0f, 7.0f, 66.0f, 0.14f, 0.075f, 0.04f, 1.0f);
    g_Renderer->DrawSolidRect(p.x, p.y + 35.0f, 0.0f, 7.0f, 66.0f, 0.14f, 0.075f, 0.04f, 1.0f);
    g_Renderer->DrawSolidRect(p.x, p.y + 54.0f, 0.0f, 92.0f, 6.0f, 0.14f, 0.075f, 0.04f, 1.0f);

    // A pitched roof: broad trapezoid slope, shaded hip and substantial eaves.
    const float roof[] = {
        p.x - 61, p.y + 64, p.x + 49, p.y + 64, p.x + 29, p.y + 111, p.x - 30, p.y + 111};
    g_Renderer->DrawQuad(roof, 0.27f, 0.12f, 0.075f, 1);
    const float hip[] = {
        p.x + 49, p.y + 64, p.x + 68, p.y + 76, p.x + 42, p.y + 116, p.x + 29, p.y + 111};
    g_Renderer->DrawQuad(hip, 0.19f, 0.08f, 0.055f, 1);
    for (int row = 0; row < 6; ++row)
    {
        float t0 = row / 6.0f, t1 = (row + 0.88f) / 6.0f;
        float l0 = -61 + 31 * t0, r0 = 49 - 20 * t0;
        float l1 = -61 + 31 * t1, r1 = 49 - 20 * t1;
        int columns = 10 - row / 2;
        for (int col = 0; col < columns; ++col)
        {
            float u0 = float(col) / columns + 0.012f, u1 = float(col + 1) / columns - 0.012f;
            float tile[] = {p.x + l0 + (r0 - l0) * u0,
                            p.y + 64 + 47 * t0,
                            p.x + l0 + (r0 - l0) * u1,
                            p.y + 64 + 47 * t0,
                            p.x + l1 + (r1 - l1) * u1,
                            p.y + 64 + 47 * t1,
                            p.x + l1 + (r1 - l1) * u0,
                            p.y + 64 + 47 * t1};
            float variation = 0.025f * ((row * 7 + col * 3 + index) % 4);
            g_Renderer->DrawQuad(tile, 0.43f + variation, 0.21f + variation, 0.12f + variation, 1);
        }
    }
    g_Renderer->DrawSolidRect(p.x - 6, p.y + 63, 0, 114, 5, 0.12f, 0.065f, 0.035f, 1);
    g_Renderer->DrawSolidRect(p.x, p.y + 113, 0, 64, 5, 0.52f, 0.29f, 0.16f, 1);

    g_Renderer->DrawSolidRect(p.x, p.y + 19.0f, 0.0f, 20.0f, 38.0f, 0.15f, 0.09f, 0.06f, 1.0f);
    for (int side = -1; side <= 1; side += 2)
    {
        const float windowX = p.x + side * 28.0f;
        g_Renderer->DrawSolidRect(
            windowX, p.y + 43.0f, 0.0f, 21.0f, 23.0f, 0.10f, 0.07f, 0.05f, 1.0f);
        g_Renderer->DrawSolidRect(
            windowX, p.y + 43.0f, 0.0f, 14.0f, 16.0f, 0.96f, 0.54f, 0.18f, 0.90f);
        g_Renderer->DrawSolidRect(
            windowX, p.y + 43.0f, 0.0f, 2.0f, 16.0f, 0.16f, 0.09f, 0.05f, 1.0f);
    }
}

void DrawTree(const Vec2& position, int index)
{
    const Vec2 p = Project(position);
    if (!IsVisible(p, 180))
        return;
    float scale = 0.8f + (index % 5) * 0.12f;
    float sway = std::sin(g_GameTime * 1.2f + index) * 2.0f;
    g_Renderer->DrawCircle(p.x + 18, p.y - 3, 0, 78 * scale, 22, 0.015f, 0.02f, 0.028f, 0.26f);
    g_Renderer->DrawCircle(p.x + 6, p.y, 0, 38 * scale, 11, 0.01f, 0.015f, 0.02f, 0.4f);
    g_Renderer->DrawSolidRect(
        p.x, p.y + 34 * scale, 0, 14 * scale, 68 * scale, 0.24f, 0.16f, 0.095f, 1);
    for (int bark = 0; bark < 3; ++bark)
        g_Renderer->DrawSolidRect(
            p.x - 5 + bark * 4, p.y + 30 * scale, 0, 2, 50 * scale, 0.12f, 0.08f, 0.05f, 0.7f);
    for (int branch = -1; branch <= 1; branch += 2)
    {
        float q[] = {p.x - 4,
                     p.y + 30 * scale,
                     p.x + 5,
                     p.y + 34 * scale,
                     p.x + branch * 29 * scale,
                     p.y + 65 * scale,
                     p.x + branch * 24 * scale,
                     p.y + 66 * scale};
        g_Renderer->DrawQuad(q, 0.22f, 0.14f, 0.08f, 1);
    }
    // Distinct crowns: layered conifers and irregular broadleaf clusters.
    if (index % 3 == 0)
    {
        for (int layer = 0; layer < 4; ++layer)
        {
            float w = (75 - layer * 14) * scale, y = p.y + (45 + layer * 19) * scale;
            float q[] = {p.x - w / 2 + sway,
                         y,
                         p.x + w / 2 + sway,
                         y,
                         p.x + 5 + sway,
                         y + 39 * scale,
                         p.x - 5 + sway,
                         y + 39 * scale};
            g_Renderer->DrawQuad(q, 0.085f + layer * 0.015f, 0.20f + layer * 0.025f, 0.15f, 1);
        }
    }
    else
    {
        for (int cluster = 0; cluster < 8; ++cluster)
        {
            float angle = cluster * 2.399f + index;
            float cx = p.x + std::cos(angle) * 25 * scale + sway;
            float cy = p.y + (75 + std::sin(angle) * 20) * scale;
            g_Renderer->DrawCircle(cx, cy, 0, 53 * scale, 44 * scale, 0.095f, 0.22f, 0.14f, 1);
            for (int leaf = 0; leaf < 5; ++leaf)
            {
                float la = leaf * 1.7f + cluster;
                g_Renderer->DrawCircle(cx + std::cos(la) * 15 * scale,
                                       cy + std::sin(la) * 12 * scale,
                                       0,
                                       15 * scale,
                                       9 * scale,
                                       0.16f,
                                       0.31f,
                                       0.19f,
                                       0.65f);
            }
        }
    }
}

void DrawCharacter(const Vec2& position,
                   float r,
                   float g,
                   float b,
                   bool player,
                   float npcMotion = 0.0f,
                   float npcPhase = 0.0f)
{
    const Vec2 p = Project(position);
    if (!IsVisible(p))
        return;
    const float moveAmount = player ? (g_PlayerMoving ? 1.0f : 0.0f) : npcMotion;
    const float phase = player ? g_GameTime * 10.0f : npcPhase;
    const float walk = std::sin(phase) * 5.0f * moveAmount;
    const float bob = std::fabs(std::sin(phase)) * 2.0f * moveAmount;

    // Soft contact shadow with a wider translucent penumbra.
    g_Renderer->DrawCircle(p.x + 5.0f, p.y, 0.0f, 43.0f, 14.0f, 0.01f, 0.012f, 0.018f, 0.16f);
    g_Renderer->DrawCircle(p.x + 2.0f, p.y + 1.0f, 0.0f, 31.0f, 9.0f, 0.01f, 0.012f, 0.018f, 0.34f);
    // Animated legs and boots.
    g_Renderer->DrawSolidRect(
        p.x - 7.0f + walk * 0.35f, p.y + 12.0f, 0.0f, 7.0f, 22.0f, 0.13f, 0.12f, 0.13f, 1.0f);
    g_Renderer->DrawSolidRect(
        p.x + 7.0f - walk * 0.35f, p.y + 12.0f, 0.0f, 7.0f, 22.0f, 0.13f, 0.12f, 0.13f, 1.0f);
    g_Renderer->DrawSolidRect(
        p.x - 8.0f + walk * 0.55f, p.y + 3.0f, 0.0f, 12.0f, 7.0f, 0.07f, 0.055f, 0.045f, 1.0f);
    g_Renderer->DrawSolidRect(
        p.x + 8.0f - walk * 0.55f, p.y + 3.0f, 0.0f, 12.0f, 7.0f, 0.07f, 0.055f, 0.045f, 1.0f);
    // Tunic, belt, arms and cloak create a readable medieval silhouette.
    g_Renderer->DrawDiamond(p.x,
                            p.y + 29.0f + bob,
                            0.0f,
                            player ? 34.0f : 30.0f,
                            46.0f,
                            r * 0.65f,
                            g * 0.65f,
                            b * 0.65f,
                            1.0f);
    g_Renderer->DrawSolidRect(
        p.x, p.y + 32.0f + bob, 0.0f, player ? 25.0f : 22.0f, 38.0f, r, g, b, 1.0f);
    g_Renderer->DrawSolidRect(
        p.x, p.y + 25.0f + bob, 0.0f, 28.0f, 5.0f, 0.20f, 0.11f, 0.055f, 1.0f);
    g_Renderer->DrawSolidRect(p.x - 17.0f - walk * 0.25f,
                              p.y + 32.0f + bob,
                              0.0f,
                              7.0f,
                              29.0f,
                              r * 0.82f,
                              g * 0.82f,
                              b * 0.82f,
                              1.0f);
    g_Renderer->DrawSolidRect(p.x + 17.0f + walk * 0.25f,
                              p.y + 32.0f + bob,
                              0.0f,
                              7.0f,
                              29.0f,
                              r * 0.82f,
                              g * 0.82f,
                              b * 0.82f,
                              1.0f);
    // Neck, round head, hair and face highlight.
    g_Renderer->DrawSolidRect(p.x, p.y + 51.0f + bob, 0.0f, 8.0f, 9.0f, 0.55f, 0.38f, 0.28f, 1.0f);
    g_Renderer->DrawCircle(p.x, p.y + 61.0f + bob, 0.0f, 23.0f, 25.0f, 0.70f, 0.52f, 0.38f, 1.0f);
    g_Renderer->DrawCircle(p.x - 2.0f,
                           p.y + 68.0f + bob,
                           0.0f,
                           23.0f,
                           13.0f,
                           player ? 0.12f : 0.20f,
                           player ? 0.12f : 0.14f,
                           player ? 0.16f : 0.10f,
                           1.0f);
    g_Renderer->DrawSolidRect(
        p.x + 6.0f, p.y + 62.0f + bob, 0.0f, 3.0f, 3.0f, 0.86f, 0.76f, 0.56f, 0.85f);
    if (player)
    {
        g_Renderer->DrawSolidRect(
            p.x - 20.0f, p.y + 29.0f + bob, 0.0f, 5.0f, 38.0f, 0.72f, 0.72f, 0.66f, 1.0f);
        if (g_AttackFlash > 0.0f)
        {
            const Vec2 projectedFacing((g_Facing.x - g_Facing.y) * 24.0f,
                                       -(g_Facing.x + g_Facing.y) * 12.0f);
            g_Renderer->DrawDiamond(p.x + projectedFacing.x,
                                    p.y + 25.0f + projectedFacing.y,
                                    0.0f,
                                    48.0f,
                                    18.0f,
                                    0.90f,
                                    0.78f,
                                    0.38f,
                                    0.75f);
        }
    }
}

void DrawMonster(const Monster& monster)
{
    const Vec2 p = Project(monster.GetWorldPosition());
    const float pulse = monster.IsKnockedBack() ? 0.0f : 3.0f * std::sin(g_GameTime * 7.0f);
    g_Renderer->DrawDiamond(
        p.x, p.y + 13.0f, 0.0f, 42.0f + pulse, 31.0f, 0.25f, 0.06f, 0.09f, 0.95f);
    g_Renderer->DrawSolidRect(p.x - 8.0f, p.y + 17.0f, 0.0f, 5.0f, 4.0f, 0.95f, 0.72f, 0.30f, 1.0f);
    g_Renderer->DrawSolidRect(p.x + 8.0f, p.y + 17.0f, 0.0f, 5.0f, 4.0f, 0.95f, 0.72f, 0.30f, 1.0f);
}

void DrawAnimal(const Animal& animal)
{
    const Vec2 p = Project(animal.GetWorldPosition());
    if (!IsVisible(p))
        return;
    const float step =
        animal.IsKnockedBack() ? 0.0f : std::sin(g_GameTime * 8.0f + animal.animationOffset) * 4.0f;
    float r = 0.42f, g = 0.30f, b = 0.20f;
    float bodyWidth = 42.0f, bodyHeight = 24.0f;
    if (animal.kind == Animal::DEER)
    {
        r = 0.48f;
        g = 0.34f;
        b = 0.20f;
        bodyWidth = 46.0f;
    }
    if (animal.kind == Animal::WOLF)
    {
        r = 0.30f;
        g = 0.33f;
        b = 0.35f;
        bodyWidth = 44.0f;
    }

    g_Renderer->DrawCircle(p.x + 6.0f, p.y, 0.0f, 54.0f, 13.0f, 0.01f, 0.015f, 0.016f, 0.30f);
    g_Renderer->DrawSolidRect(p.x - 12.0f + step * 0.2f,
                              p.y + 9.0f,
                              0.0f,
                              5.0f,
                              20.0f,
                              r * 0.55f,
                              g * 0.55f,
                              b * 0.55f,
                              1.0f);
    g_Renderer->DrawSolidRect(p.x + 13.0f - step * 0.2f,
                              p.y + 9.0f,
                              0.0f,
                              5.0f,
                              20.0f,
                              r * 0.55f,
                              g * 0.55f,
                              b * 0.55f,
                              1.0f);
    g_Renderer->DrawCircle(p.x, p.y + 23.0f, 0.0f, bodyWidth, bodyHeight, r, g, b, 1.0f);
    g_Renderer->DrawCircle(
        p.x + 23.0f, p.y + 31.0f, 0.0f, 22.0f, 20.0f, r * 0.92f, g * 0.92f, b * 0.92f, 1.0f);
    g_Renderer->DrawCircle(p.x + 31.0f, p.y + 30.0f, 0.0f, 4.0f, 4.0f, 0.07f, 0.05f, 0.04f, 1.0f);

    if (animal.kind == Animal::DEER)
    {
        g_Renderer->DrawSolidRect(
            p.x + 19.0f, p.y + 45.0f, 0.0f, 3.0f, 19.0f, 0.25f, 0.15f, 0.08f, 1.0f);
        g_Renderer->DrawSolidRect(
            p.x + 28.0f, p.y + 45.0f, 0.0f, 3.0f, 19.0f, 0.25f, 0.15f, 0.08f, 1.0f);
    }
    else if (animal.kind == Animal::BOAR)
    {
        g_Renderer->DrawSolidRect(
            p.x + 35.0f, p.y + 28.0f, 0.0f, 9.0f, 3.0f, 0.82f, 0.76f, 0.60f, 1.0f);
    }
    else
    {
        g_Renderer->DrawDiamond(p.x - 25.0f, p.y + 26.0f, 0.0f, 24.0f, 11.0f, r, g, b, 1.0f);
        g_Renderer->DrawCircle(
            p.x + 24.0f, p.y + 34.0f, 0.0f, 4.0f, 4.0f, 0.78f, 0.20f, 0.12f, 1.0f);
    }
}

void DrawLantern(const Vec2& position)
{
    const Vec2 p = Project(position);
    if (!IsVisible(p))
        return;
    const float flicker = 0.92f + std::sin(g_GameTime * 11.0f + position.x) * 0.08f;
    // Additive-looking glow is approximated with layered transparent circles.
    g_Renderer->DrawCircle(
        p.x, p.y + 49.0f, 0.0f, 100.0f, 82.0f, 0.95f, 0.40f, 0.08f, 0.045f * flicker);
    g_Renderer->DrawCircle(
        p.x, p.y + 49.0f, 0.0f, 62.0f, 52.0f, 1.0f, 0.52f, 0.12f, 0.09f * flicker);
    g_Renderer->DrawSolidRect(p.x, p.y + 24.0f, 0.0f, 5.0f, 48.0f, 0.14f, 0.10f, 0.07f, 1.0f);
    g_Renderer->DrawDiamond(p.x, p.y + 50.0f, 0.0f, 21.0f, 28.0f, 0.22f, 0.14f, 0.07f, 1.0f);
    g_Renderer->DrawCircle(p.x, p.y + 50.0f, 0.0f, 10.0f, 15.0f, 1.0f, 0.64f, 0.18f, 0.95f);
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

    int seconds = static_cast<int>(g_GameTime);
    std::wstring timeText = L"튜토리얼 시간  " + std::to_wstring(seconds / 60) + L":" +
                            (seconds % 60 < 10 ? L"0" : L"") + std::to_wstring(seconds % 60) +
                            L" / 5:00";
    DrawGameText(g_WindowWidth * 0.5f - 245.0f, top - 36.0f, timeText, 0.72f, 0.77f, 0.76f);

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
                 L"F1 회암 마을   F2 사냥터   F5 모니터   F6 잿불 들녘   F7 솔바람 고개",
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
    for (int y = -25; y <= 33; ++y)
    {
        for (int x = -28; x <= 32; ++x)
        {
            Actor& tile = g_Scene.Create<Actor>(terrain, Vec2(float(x), float(y)));
            tile.name = "GroundTile";
            tile.culling = [&tile]()
            {
                return IsVisible(Project(tile.GetWorldPosition()), 70);
            };
            tile.SetLayer(ActorLayer::Ground);
            tile.onRender = [](const Actor& actor, Renderer&)
            {
                DrawGroundTile(actor.GetWorldPosition());
            };
        }
    }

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
            if (i < 16)
                renderer.SetLight(static_cast<int>(i), screen.x, screen.y + 28, 190);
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
            UpdateNpc(static_cast<Npc&>(actor), dt);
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
                          motion.phase);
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
        renderer.DrawSolidRect(p.x, p.y + 4, 0, 16, 9, 0.38f, 0.22f, 0.12f, 1);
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
        renderer.DrawDiamond(p.x, p.y + 8, 0, 28, 28, 0.08f, 0.05f, 0.11f, 1);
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

void RequestAttack()
{
    Attack();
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
    scene.name = L"세 마을·숲·호수";
    scene.objective = ObjectiveText();
    scene.backgroundSimulation = true;
    for (const VillageState& state : g_Society.villages)
    {
        MonitorSettlement village;
        village.id = state.id;
        village.name = state.name;
        village.chaos = state.chaos;
        village.residentDeaths = state.deaths;
        village.residentAssaults = state.assaults;
        village.treasury = state.treasury;
        village.food = state.food;
        village.trades = state.trades;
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
