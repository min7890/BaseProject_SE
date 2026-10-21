#include "stdafx.h"
#include "VillageSociety.h"
#include "Profiler.h"
#include <algorithm>
#include <cmath>
#include <queue>
#include <chrono>
#include <fstream>
#include <Windows.h>

namespace
{
struct Job
{
    std::wstring name;
    int hp;
    int attack;
    int defense;
    int wage;
};

const Job kJobs[] = {{L"경비병", 160, 18, 4, 3},
                     {L"장인", 130, 16, 3, 4},
                     {L"상인", 100, 10, 1, 2},
                     {L"농부", 110, 14, 2, 2},
                     {L"치료사", 90, 8, 1, 3},
                     {L"학자", 90, 8, 0, 3},
                     {L"어부", 110, 14, 2, 2},
                     {L"배달부", 100, 12, 1, 2}};
const int kResidentJobs[] = {0, 1, 2, 5, 4, 3, 1, 6, 3, 1, 0, 1,
                             1, 4, 3, 3, 2, 2, 1, 7, 4, 0, 5, 3};
constexpr int kWidth = 61;
constexpr int kHeight = 59;
const int kDx[] = {1, -1, 0, 0};
const int kDy[] = {0, 0, 1, -1};
const std::wstring kPersonalities[] = {L"사교적", L"신중함", L"근면함", L"실리적"};

float Distance(Vec2 a, Vec2 b)
{
    const float x = a.x - b.x, y = a.y - b.y;
    return std::sqrt(x * x + y * y);
}

Vec2 Cell(int index)
{
    return Vec2(float(index % kWidth - 28), float(index / kWidth - 25));
}

bool Contains(const std::vector<int>& values, int value)
{
    return std::find(values.begin(), values.end(), value) != values.end();
}
} // namespace

VillageSociety::VillageSociety()
{
    villages[0].id = "village_greyhaven";
    villages[0].name = L"회암 마을";
    villages[0].center = Vec2(-10, 0);
    villages[1].id = "village_emberfield";
    villages[1].name = L"잿불 들녘";
    villages[1].center = Vec2(21, -14);
    villages[2].id = "village_pinewatch";
    villages[2].name = L"솔바람 고개";
    villages[2].center = Vec2(20, 25);
}

const std::wstring& VillageSociety::JobName(const Npc& npc) const
{
    return kJobs[npc.occupation].name;
}

const std::wstring& VillageSociety::PersonalityName(const Npc& npc) const
{
    return kPersonalities[npc.personality];
}

bool VillageSociety::SegmentClear(Vec2 a, Vec2 b) const
{
    const int steps = (std::max)(1, int(std::ceil(Distance(a, b) / 0.2f)));
    for (int i = 0; i <= steps; ++i)
    {
        const float t = float(i) / steps;
        if (!m_Walkable(Vec2(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t)))
            return false;
    }
    return true;
}

void VillageSociety::Reset(ActorCollection<Npc>& residents,
                           std::function<bool(const Vec2&)> walkable,
                           std::uint64_t navigationSignature)
{
    PROFILE_SCOPE("society.reset_navigation");
    const bool reuse =
        m_NavigationSignature == navigationSignature && m_NextNavigationCell == kWidth * kHeight;
    std::vector<unsigned char> previousLinks = std::move(m_Links);
    *this = VillageSociety();
    m_Walkable = std::move(walkable);
    m_NavigationSignature = navigationSignature;
    m_Links.assign(kWidth * kHeight, 0);
    if (reuse)
    {
        m_Links = std::move(previousLinks);
        m_NextNavigationCell = m_Links.size();
    }
    const bool loaded = !reuse && LoadNavigation();
    Profiler::Get().Gauge("navigation_cache_memory_hit", reuse ? 1 : 0);
    Profiler::Get().Gauge("navigation_cache_disk_hit", loaded ? 1 : 0);
    Profiler::Get().Gauge("navigation_build_progress", NavigationProgress());
    for (size_t i = 0; i < residents.size(); ++i)
    {
        Npc& npc = residents[i];
        npc.village = int(i / 8) % 3;
        npc.occupation = kResidentJobs[i % 24];
        npc.personality = int(i % 4);
        const Job& job = kJobs[npc.occupation];
        npc.maxHealth = job.hp + int(i % 2) * 10;
        npc.health = npc.maxHealth;
        npc.attackPower = job.attack;
        npc.defense = job.defense;
        npc.coins = 20 + int(i % 5) * 5;
        npc.cargo = 0;
        npc.destinationVillage = npc.village;
        npc.actionTime = 5.0f + float(i % 8);
        npc.workTime = 0;
        npc.mealTime = float(i % 8);
        npc.routeRetry = 0;
        npc.route.clear();
        npc.routeIndex = 0;
        npc.knownRumors.clear();
        npc.activity = L"출근";
        npc.meeting = false;
    }
    Announce("lake_voice", L"회암 호수에서 죽은 사람의 목소리가 들린다", 0, residents);
    Announce("harvest", L"잿불 들녘의 수확이 좋아 곡식을 내다 팔고 있다", 1, residents);
    Announce("timber", L"솔바람 고개가 목재를 구할 일손과 상인을 찾는다", 2, residents);
}

float VillageSociety::NavigationProgress() const
{
    return float(m_NextNavigationCell) / float(kWidth * kHeight);
}

bool VillageSociety::LoadNavigation()
{
    PROFILE_SCOPE("society.navigation_cache_load");
    std::ifstream input("Cache/tutorial_navigation_v2.txt");
    std::string magic;
    int version = 0, width = 0, height = 0;
    std::uint64_t signature = 0, expectedHash = 0;
    if (!(input >> magic >> version >> width >> height >> signature >> expectedHash) ||
        magic != "VILLAGE_NAV" || version != 2 || width != kWidth || height != kHeight ||
        signature != m_NavigationSignature)
        return false;
    std::vector<unsigned char> links(kWidth * kHeight);
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char& link : links)
    {
        int value = 0;
        if (!(input >> value) || value < 0 || value > 15)
            return false;
        link = static_cast<unsigned char>(value);
        hash = (hash ^ link) * 1099511628211ull;
    }
    input >> std::ws;
    if (!input.eof() || hash != expectedHash)
        return false;
    for (int index = 0; index < kWidth * kHeight; ++index)
        for (int direction = 0; direction < 4; ++direction)
        {
            if (!(links[index] & (1 << direction)))
                continue;
            const int x = index % kWidth + kDx[direction];
            const int y = index / kWidth + kDy[direction];
            if (x < 0 || x >= kWidth || y < 0 || y >= kHeight ||
                !(links[y * kWidth + x] & (1 << (direction ^ 1))))
                return false;
        }
    m_Links = std::move(links);
    m_NextNavigationCell = m_Links.size();
    return true;
}

void VillageSociety::SaveNavigation() const
{
    PROFILE_SCOPE("society.navigation_cache_save");
    if (!CreateDirectoryW(L"Cache", nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
    {
        Profiler::Get().Count("navigation_cache_save_errors");
        return;
    }
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char link : m_Links)
        hash = (hash ^ link) * 1099511628211ull;
    std::ofstream output("Cache/tutorial_navigation_v2.tmp", std::ios::trunc);
    output << "VILLAGE_NAV 2 " << kWidth << ' ' << kHeight << ' ' << m_NavigationSignature << ' '
           << hash << '\n';
    for (unsigned char link : m_Links)
        output << int(link) << ' ';
    output.flush();
    const bool written = bool(output);
    output.close();
    if (!written || !MoveFileExW(L"Cache/tutorial_navigation_v2.tmp",
                                 L"Cache/tutorial_navigation_v2.txt",
                                 MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        Profiler::Get().Count("navigation_cache_save_errors");
}

bool VillageSociety::BuildNavigationStep()
{
    if (m_NextNavigationCell == m_Links.size())
        return true;
    PROFILE_SCOPE("society.navigation_build_step");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(4);
    do
    {
        const int index = int(m_NextNavigationCell++);
        for (int direction : {0, 2})
        {
            const int x = index % kWidth + kDx[direction];
            const int y = index / kWidth + kDy[direction];
            if (x < kWidth && y < kHeight && SegmentClear(Cell(index), Cell(y * kWidth + x)))
            {
                m_Links[index] |= 1 << direction;
                m_Links[y * kWidth + x] |= 1 << (direction ^ 1);
            }
        }
    } while (m_NextNavigationCell < m_Links.size() && std::chrono::steady_clock::now() < deadline);
    Profiler::Get().Gauge("navigation_build_progress", NavigationProgress());
    if (m_NextNavigationCell == m_Links.size())
    {
        SaveNavigation();
        return true;
    }
    return false;
}

void VillageSociety::Learn(Npc& npc, int rumor)
{
    if (!Contains(npc.knownRumors, rumor))
        npc.knownRumors.push_back(rumor);
}

void VillageSociety::Announce(const std::string& key,
                              const std::wstring& text,
                              int village,
                              ActorCollection<Npc>& residents)
{
    for (const SocialRumor& rumor : rumors)
        if (rumor.key == key)
            return;
    if (rumors.size() >= 64)
        return;
    const int id = int(rumors.size());
    rumors.push_back({key, text, village});
    villages[village].rumors.push_back(id);
    for (size_t i = 0; i < residents.size(); ++i)
    {
        Npc& npc = residents[i];
        if (npc.IsActive() && npc.health > 0 &&
            Distance(npc.GetWorldPosition(), villages[village].center) < 6)
            Learn(npc, id);
    }
}

void VillageSociety::RecordAssault(Npc& victim, ActorCollection<Npc>& residents)
{
    // Attribute the incident to where it happened, including visiting merchants.
    int location = victim.village;
    for (int v = 0; v < 3; ++v)
        if (Distance(victim.GetWorldPosition(), villages[v].center) <
            Distance(victim.GetWorldPosition(), villages[location].center))
            location = v;
    VillageState& village = villages[location];
    ++village.assaults;
    village.chaos = (std::min)(100, village.chaos + 8);
    if (victim.health <= 0)
    {
        ++village.deaths;
        village.chaos = (std::min)(100, village.chaos + 25);
    }
    Announce("violence_" + village.id,
             village.name + L"에서 여행자가 주민을 공격했다",
             location,
             residents);
    if (victim.health <= 0)
        Announce("death_" + village.id + "_" + std::to_string(village.deaths),
                 village.name + L"에서 주민이 여행자의 공격으로 숨졌다",
                 location,
                 residents);
}

void VillageSociety::PlanRoute(Npc& npc, Vec2 target)
{
    PROFILE_SCOPE("society.path_search");
    npc.route.clear();
    npc.routeIndex = 0;
    npc.routeRetry = 2.0f;
    int start = -1, goal = -1;
    float startDistance = 2.5f, goalDistance = 2.5f;
    for (int i = 0; i < kWidth * kHeight; ++i)
    {
        if (!m_Links[i])
            continue;
        float distance = Distance(npc.GetWorldPosition(), Cell(i));
        if (distance < startDistance && SegmentClear(npc.GetWorldPosition(), Cell(i)))
        {
            start = i;
            startDistance = distance;
        }
        distance = Distance(target, Cell(i));
        if (distance < goalDistance && SegmentClear(target, Cell(i)))
        {
            goal = i;
            goalDistance = distance;
        }
    }
    if (start < 0 || goal < 0)
        return;
    std::vector<int> previous(kWidth * kHeight, -1);
    std::queue<int> pending;
    previous[start] = start;
    pending.push(start);
    while (!pending.empty() && previous[goal] < 0)
    {
        const int current = pending.front();
        pending.pop();
        for (int d = 0; d < 4; ++d)
        {
            if (!(m_Links[current] & (1 << d)))
                continue;
            const int next = current + kDx[d] + kDy[d] * kWidth;
            if (previous[next] < 0)
            {
                previous[next] = current;
                pending.push(next);
            }
        }
    }
    if (previous[goal] < 0)
    {
        Profiler::Get().Count("society.path_unreachable");
        return;
    }
    for (int cell = goal; cell != start; cell = previous[cell])
        npc.route.push_back(Cell(cell));
    npc.route.push_back(Cell(start));
    std::reverse(npc.route.begin(), npc.route.end());
    npc.route.push_back(target);
}

bool VillageSociety::MoveTo(Npc& npc, Vec2 target, float dt)
{
    npc.wander.moving = false;
    if (Distance(npc.GetWorldPosition(), target) < 0.15f)
    {
        npc.route.clear();
        npc.routeRetry = 0;
        return true;
    }
    npc.routeRetry -= dt;
    if (npc.route.empty() && npc.routeRetry <= 0)
        PlanRoute(npc, target);
    if (npc.routeIndex >= npc.route.size())
        return false;
    const Vec2 position = npc.GetWorldPosition();
    const Vec2 point = npc.route[npc.routeIndex];
    const float distance = Distance(position, point);
    if (distance < 0.05f)
    {
        ++npc.routeIndex;
        return false;
    }
    const float step = (std::min)(distance, dt * 1.5f);
    const Vec2 next(position.x + (point.x - position.x) * step / distance,
                    position.y + (point.y - position.y) * step / distance);
    if (!SegmentClear(position, next))
    {
        npc.route.clear();
        return false;
    }
    npc.SetWorldPosition(next);
    npc.wander.moving = true;
    npc.wander.phase += step * 9;
    return false;
}

void VillageSociety::UpdateResident(Npc& npc, float dt)
{
    if (NavigationProgress() < 1 || !npc.IsActive() || npc.health <= 0 || npc.IsKnockedBack())
        return;
    const bool traveler =
        npc.occupation == 2 || npc.occupation == 7 || (npc.village == 1 && npc.occupation == 0);
    VillageState& home = villages[npc.village];
    if (npc.destinationVillage != npc.village)
    {
        npc.activity = L"마을 간 왕래";
        if (MoveTo(npc, villages[npc.destinationVillage].center, dt))
        {
            VillageState& market = villages[npc.destinationVillage];
            if (npc.cargo > 0 && market.treasury >= npc.cargo * 3)
            {
                market.treasury -= npc.cargo * 3;
                npc.coins += npc.cargo * 3;
                market.food += npc.cargo;
                ++market.trades;
                npc.cargo = 0;
            }
            npc.activity = L"장터 교류";
            npc.actionTime -= dt;
            if (npc.actionTime <= 0)
            {
                npc.destinationVillage = npc.village;
                npc.actionTime = 18;
            }
        }
        return;
    }
    const Vec2 meetingPoint(home.center.x + float(npc.GetId() % 4) * 0.6f - 0.9f,
                            home.center.y + float((npc.GetId() / 4) % 2) * 0.6f - 0.3f);
    if (!MoveTo(npc, npc.meeting ? meetingPoint : npc.wander.home, dt))
    {
        npc.activity = L"출근·귀향";
        return;
    }
    npc.activity = npc.meeting           ? L"장터·이웃 교류"
                   : npc.occupation == 0 ? L"마을 경계"
                                         : L"직업 활동";
    if (!npc.meeting)
        npc.workTime += dt * (npc.personality == 2 ? 1.25f : 1.0f);
    if (npc.workTime >= 8)
    {
        npc.workTime -= 8;
        const int wage = (std::min)(home.treasury, kJobs[npc.occupation].wage);
        home.treasury -= wage;
        npc.coins += wage;
        // Production represents food or goods bartered for food at the village market.
        home.food =
            (std::min)(500, home.food + (npc.occupation == 3 || npc.occupation == 6 ? 3 : 1));
    }
    npc.actionTime -= dt;
    if (traveler && npc.actionTime <= 0)
    {
        const int cargoLimit = npc.personality == 3 ? 4 : 3;
        const int quantity =
            (std::min)((std::max)(0, cargoLimit - npc.cargo), (std::min)(home.food, npc.coins / 2));
        home.food -= quantity;
        home.treasury += quantity * 2;
        npc.coins -= quantity * 2;
        npc.cargo += quantity;
        npc.destinationVillage = (npc.village + 1) % 3;
        npc.actionTime = 10;
        npc.route.clear();
        npc.routeRetry = 0;
    }
    // Local residents meet at the square between working periods.
    else if (!traveler && npc.actionTime <= 0)
    {
        npc.activity = L"장터·이웃 교류";
        npc.destinationVillage = npc.village;
        npc.meeting = !npc.meeting;
        npc.actionTime = npc.meeting && npc.personality == 0   ? 22.0f
                         : npc.meeting && npc.personality == 1 ? 8.0f
                                                               : 15.0f;
        npc.route.clear();
        npc.routeRetry = 0;
    }
}

void VillageSociety::Update(float dt, ActorCollection<Npc>& residents)
{
    PROFILE_SCOPE("society.update");
    if (!BuildNavigationStep())
        return;
    m_SocialTime += dt;
    if (m_SocialTime < 1)
        return;
    m_SocialTime -= 1;
    std::vector<std::vector<int>> previous;
    for (const Npc& npc : residents)
        previous.push_back(npc.knownRumors);
    for (size_t i = 0; i < residents.size(); ++i)
    {
        Npc& npc = residents[i];
        if (!npc.IsActive() || npc.health <= 0)
            continue;
        npc.mealTime += 1;
        if (npc.mealTime >= 20)
        {
            for (VillageState& village : villages)
                if (Distance(npc.GetWorldPosition(), village.center) < 6 && npc.coins >= 2 &&
                    village.food > 0)
                {
                    npc.coins -= 2;
                    village.treasury += 2;
                    --village.food;
                    ++village.trades;
                    npc.mealTime = 0;
                    break;
                }
        }
        for (size_t j = 0; j < residents.size(); ++j)
        {
            const Npc& other = residents[j];
            const float talkDistance = npc.personality == 0   ? 3.5f
                                       : npc.personality == 1 ? 1.5f
                                                              : 2.5f;
            if (i == j || !other.IsActive() || other.health <= 0 ||
                Distance(npc.GetWorldPosition(), other.GetWorldPosition()) > talkDistance)
                continue;
            for (int id : previous[j])
                if (!Contains(npc.knownRumors, id))
                {
                    Learn(npc, id);
                    ++m_Transfers;
                }
        }
        for (VillageState& village : villages)
        {
            if (Distance(npc.GetWorldPosition(), village.center) >= 6)
                continue;
            for (int id : npc.knownRumors)
                if (!Contains(village.rumors, id))
                {
                    village.rumors.push_back(id);
                    if (rumors[id].key.find("violence_") == 0 || rumors[id].key.find("death_") == 0)
                        village.chaos = (std::min)(100, village.chaos + 5);
                }
        }
    }
    Profiler::Get().Gauge("society.rumor_transfers", m_Transfers);
    int money = 0;
    for (const Npc& npc : residents)
        money += npc.coins;
    for (const VillageState& village : villages)
    {
        money += village.treasury;
        Profiler::Get().Gauge(village.id + ".chaos", village.chaos);
        Profiler::Get().Gauge(village.id + ".treasury", village.treasury);
        Profiler::Get().Gauge(village.id + ".food", village.food);
        Profiler::Get().Gauge(village.id + ".trades", village.trades);
        Profiler::Get().Gauge(village.id + ".resident_deaths", village.deaths);
        Profiler::Get().Gauge(village.id + ".resident_assaults", village.assaults);
    }
    // Includes dead residents' unlooted money; transfers must conserve this total.
    Profiler::Get().Gauge("society.money_total", money);
}
