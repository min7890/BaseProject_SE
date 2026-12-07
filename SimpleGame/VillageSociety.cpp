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
// Stable personal names keep residents recognizable across resets and village travel.
const wchar_t* const kResidentNames[] = {
    L"브루노", L"에이든", L"루카스", L"레온", L"테오", L"노아", L"리암", L"에단", L"오웬", L"로건",
    L"엘리엇", L"아서", L"헨리", L"올리버", L"오스카", L"펠릭스", L"휴고", L"마일로", L"핀", L"이안",
    L"에밀", L"루이스", L"율리안", L"마르코", L"다니엘", L"다비드", L"시몬", L"가브리엘", L"라파엘", L"니콜라",
    L"빅터", L"빈센트", L"알렉스", L"벤자민", L"사무엘", L"토마스", L"토비아스", L"마티아스", L"로렌스", L"세드릭",
    L"로빈", L"에드윈", L"알프레드", L"프레드", L"조엘", L"요한", L"카를", L"안톤", L"에릭", L"아드리안",
    L"클라라", L"엠마", L"소피아", L"올리비아", L"아멜리아", L"샬럿", L"엘라", L"미아", L"릴리", L"로즈",
    L"루시", L"앨리스", L"그레이스", L"에바", L"아이리스", L"루나", L"노라", L"레아", L"한나", L"사라",
    L"안나", L"마리아", L"엘레나", L"이사벨", L"줄리아", L"에밀리", L"마틸다", L"세실리아", L"비올라", L"리디아",
    L"실비아", L"베라", L"니나", L"로라", L"플로라", L"아델", L"오드리", L"셀린", L"비비안", L"에스텔",
    L"카밀라", L"테레사", L"헬레나", L"마르타", L"조안나", L"엘리사", L"베아트리체", L"아그네스", L"프리다", L"잉그리드"
};
static_assert(sizeof(kResidentNames) / sizeof(kResidentNames[0]) >= WorldLayout::ResidentCount,
              "Every resident needs a personal name.");
constexpr int kWidth = WorldLayout::Width;
constexpr int kHeight = WorldLayout::Height;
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
    return Vec2(float(index % kWidth + WorldLayout::MinX),
                float(index / kWidth + WorldLayout::MinY));
}

bool Contains(const std::vector<int>& values, int value)
{
    return std::find(values.begin(), values.end(), value) != values.end();
}
} // namespace

VillageSociety::VillageSociety()
{
    const char* ids[] = {"village_greyhaven",
                         "village_emberfield",
                         "village_pinewatch",
                         "village_silverbrook",
                         "village_duskford"};
    const wchar_t* names[] = {
        L"회암 마을", L"잿불 들녘", L"솔바람 고개", L"은빛 여울", L"황혼 나루"};
    for (int v = 0; v < WorldLayout::VillageCount; ++v)
    {
        villages[v].id = ids[v];
        villages[v].name = names[v];
        villages[v].center = WorldLayout::Center(v);
        villages[v].treasury = 1000;
        villages[v].food = 200;
    }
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
        npc.village = WorldLayout::ResidentVillage(i);
        const int slot = WorldLayout::ResidentSlot(i);
        // Every village has travelers, producers, guards and service professions.
        npc.occupation = kResidentJobs[slot % 24];
        if (slot == 2 || slot == 12)
            npc.occupation = 2;
        if (slot == 17)
            npc.occupation = 7;
        npc.personality = int(i % 4);
        const Job& job = kJobs[npc.occupation];
        npc.displayName = kResidentNames[i];
        npc.maxHealth = job.hp + int(i % 2) * 10;
        npc.health = npc.maxHealth;
        npc.attackPower = job.attack;
        npc.defense = job.defense;
        npc.coins = 20 + int(i % 5) * 5;
        npc.cargo = 0;
        npc.destinationVillage = npc.village;
        npc.actionTime = 4.0f + float(i % 9) * 0.65f;
        npc.workTime = 0;
        npc.mealTime = float(i % 8);
        npc.routeRetry = 0;
        npc.stalledTime = 0;
        npc.route.clear();
        npc.routeIndex = 0;
        npc.knownRumors.clear();
        npc.rumorLearnedAt.clear();
        npc.activity = L"출근";
        npc.meeting = false;
        const Vec2 center = villages[npc.village].center;
        const float workRadius = npc.occupation == 0 || npc.occupation == 3 ? 7.5f : 5.5f;
        // Different professions and slots walk to separate work sites, not one central square.
        npc.workplace = npc.wander.home;
        for (int attempt = 0; attempt < 32; ++attempt)
        {
            const float angle = slot * 2.3999632f + attempt * 0.31f;
            const Vec2 candidate(center.x + std::cos(angle) * workRadius,
                                 center.y + std::sin(angle) * workRadius);
            if (Distance(candidate, npc.wander.home) > 1.0f && m_Walkable(candidate) &&
                m_Walkable(Vec2(candidate.x + 0.3f, candidate.y)) &&
                m_Walkable(Vec2(candidate.x - 0.3f, candidate.y)) &&
                m_Walkable(Vec2(candidate.x, candidate.y + 0.3f)) &&
                m_Walkable(Vec2(candidate.x, candidate.y - 0.3f)))
            {
                npc.workplace = candidate;
                break;
            }
        }
        if (slot % 5 == 0)
            SetMeeting(npc, true);
    }
    Announce("lake_voice", L"회암 호수에서 죽은 사람의 목소리가 들린다", 0, residents);
    Announce("harvest", L"잿불 들녘의 수확이 좋아 곡식을 내다 팔고 있다", 1, residents);
    Announce("timber", L"솔바람 고개가 목재를 구할 일손과 상인을 찾는다", 2, residents);
    Announce("silver_fish", L"은빛 여울에 은빛 비늘을 가진 물고기가 나타났다", 3, residents);
    Announce("ferry", L"황혼 나루에서 새 교역로를 열 상인을 모집한다", 4, residents);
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

void VillageSociety::Learn(Npc& npc, int rumor, int learnedAt)
{
    if (!Contains(npc.knownRumors, rumor))
    {
        npc.knownRumors.push_back(rumor);
        npc.rumorLearnedAt.push_back(learnedAt);
    }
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
        if (npc.IsActive() && npc.health > 0 && LocatedVillage(npc.GetWorldPosition()) == village)
            Learn(npc, id, village);
    }
}

void VillageSociety::RecordAssault(Npc& victim, ActorCollection<Npc>& residents)
{
    // Attribute the incident to where it happened, including visiting merchants.
    int location = victim.village;
    for (int v = 0; v < WorldLayout::VillageCount; ++v)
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
    const auto nearest = [this](Vec2 position)
    {
        int best = -1;
        float bestDistance = 2.5f;
        const int originX = int(std::round(position.x)) - WorldLayout::MinX;
        const int originY = int(std::round(position.y)) - WorldLayout::MinY;
        for (int y = (std::max)(0, originY - 3); y <= (std::min)(kHeight - 1, originY + 3); ++y)
            for (int x = (std::max)(0, originX - 3); x <= (std::min)(kWidth - 1, originX + 3); ++x)
            {
                const int cell = y * kWidth + x;
                const float distance = Distance(position, Cell(cell));
                if (m_Links[cell] && distance < bestDistance && SegmentClear(position, Cell(cell)))
                {
                    best = cell;
                    bestDistance = distance;
                }
            }
        return best;
    };
    start = nearest(npc.GetWorldPosition());
    goal = nearest(target);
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
    const Vec2 position = npc.GetWorldPosition();
    if (Distance(position, target) < 0.15f)
    {
        npc.route.clear();
        npc.routeIndex = 0;
        npc.routeRetry = 0;
        npc.stalledTime = 0;
        return true;
    }
    Vec2 point = target;
    if (Distance(position, target) > 12 || !SegmentClear(position, target))
    {
        npc.routeRetry -= dt;
        if (npc.routeIndex >= npc.route.size())
            npc.route.clear();
        if (npc.route.empty() && npc.routeRetry <= 0)
            PlanRoute(npc, target);
        if (npc.routeIndex >= npc.route.size())
        {
            npc.stalledTime += dt;
            return false;
        }
        point = npc.route[npc.routeIndex];
        if (Distance(position, point) < 0.05f)
        {
            ++npc.routeIndex;
            return false;
        }
    }
    else
    {
        // Local square/porch movement should not wait for a snapped grid waypoint.
        npc.route.clear();
        npc.routeIndex = 0;
    }
    const float distance = Distance(position, point);
    const float step = (std::min)(distance, dt * 1.5f);
    const Vec2 next(position.x + (point.x - position.x) * step / distance,
                    position.y + (point.y - position.y) * step / distance);
    if (!SegmentClear(position, next))
    {
        npc.route.clear();
        npc.stalledTime += dt;
        return false;
    }
    npc.SetWorldPosition(next);
    npc.wander.moving = true;
    npc.wander.phase += step * 9;
    npc.stalledTime = 0;
    return false;
}

void VillageSociety::UpdateResident(Npc& npc, float dt)
{
    if (NavigationProgress() < 1 || !npc.IsActive() || npc.health <= 0 || npc.IsKnockedBack())
        return;
    if (npc.stalledTime > 2.0f)
    {
        npc.route.clear();
        npc.routeIndex = 0;
        npc.routeRetry = 0;
        npc.stalledTime = 0;
        if (npc.destinationVillage == npc.village)
            SetMeeting(npc, !npc.meeting);
        Profiler::Get().Count("society.autonomous_stall_recovery");
    }
    const bool traveler = npc.occupation == 2 || npc.occupation == 7;
    VillageState& home = villages[npc.village];
    if (npc.destinationVillage != npc.village)
    {
        npc.activity = L"마을 간 왕래";
        if (MoveTo(npc, MeetingPoint(npc, npc.destinationVillage), dt))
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
    const Vec2 meetingPoint = MeetingPoint(npc, npc.village);
    if (!MoveTo(npc, npc.meeting ? meetingPoint : npc.workplace, dt))
    {
        npc.activity = npc.stalledTime > 0.5f ? L"경로 재탐색"
                       : npc.meeting          ? L"광장 이동"
                                              : L"출근·귀향";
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
        SetMeeting(npc, false);
        const int cargoLimit = npc.personality == 3 ? 4 : 3;
        const int quantity =
            (std::min)((std::max)(0, cargoLimit - npc.cargo), (std::min)(home.food, npc.coins / 2));
        home.food -= quantity;
        home.treasury += quantity * 2;
        npc.coins -= quantity * 2;
        npc.cargo += quantity;
        // Some couriers go clockwise, others counterclockwise around the five-village ring.
        npc.destinationVillage =
            (npc.village + (npc.GetId() % 2 ? 1 : WorldLayout::VillageCount - 1)) %
            WorldLayout::VillageCount;
        npc.actionTime = 10;
        npc.route.clear();
        npc.routeRetry = 0;
    }
    // Local residents meet at the square between working periods.
    else if (!traveler && npc.actionTime <= 0)
    {
        npc.activity = L"장터·이웃 교류";
        npc.destinationVillage = npc.village;
        if (!SetMeeting(npc, !npc.meeting))
        {
            npc.activity = npc.occupation == 0 ? L"마을 경계" : L"직업 활동";
            npc.actionTime = 2.0f + float(npc.GetId() % 3);
            return;
        }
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
    m_MeetingSlots.fill(0);
    for (const Npc& npc : residents)
        if (npc.IsActive() && npc.health > 0 && npc.meeting)
            ++m_MeetingSlots[npc.village];
    std::vector<int> locations;
    for (const Npc& npc : residents)
        locations.push_back(LocatedVillage(npc.GetWorldPosition()));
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
                if (Distance(npc.GetWorldPosition(), village.center) < WorldLayout::VillageRadius &&
                    npc.coins >= 2 && village.food > 0)
                {
                    npc.coins -= 2;
                    village.treasury += 2;
                    npc.activity = L"음식 구매·조리·식사";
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
            if (i == j || locations[i] < 0 || locations[i] != locations[j] || !other.IsActive() ||
                other.health <= 0 ||
                Distance(npc.GetWorldPosition(), other.GetWorldPosition()) > talkDistance)
                continue;
            for (int id : previous[j])
                if (!Contains(npc.knownRumors, id))
                {
                    Learn(npc, id, locations[i]);
                    ++m_Transfers;
                }
        }
        // Remote villages only learn through a carrier who actually changed village.
        const int location = locations[i];
        if (location >= 0)
        {
            VillageState& village = villages[location];
            for (size_t k = 0; k < npc.knownRumors.size(); ++k)
            {
                const int id = npc.knownRumors[k];
                if (npc.rumorLearnedAt[k] == location || Contains(village.rumors, id))
                    continue;
                village.rumors.push_back(id);
                ++village.rumorDeliveries;
                if (rumors[id].key.find("violence_") == 0 || rumors[id].key.find("death_") == 0)
                    village.chaos = (std::min)(100, village.chaos + 5);
                Profiler::Get().Count("society.physical_rumor_deliveries");
            }
        }
    }
    Profiler::Get().Gauge("society.rumor_transfers", m_Transfers);
    int moving = 0, stalled = 0, idle = 0;
    for (const Npc& npc : residents)
    {
        if (!npc.IsActive() || npc.health <= 0)
            continue;
        if (npc.stalledTime > 0.5f)
            ++stalled;
        else if (npc.wander.moving)
            ++moving;
        else
            ++idle;
    }
    Profiler::Get().Gauge("society.npcs_moving", moving);
    Profiler::Get().Gauge("society.npcs_stalled", stalled);
    Profiler::Get().Gauge("society.npcs_idle", idle);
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
        Profiler::Get().Gauge(village.id + ".rumor_deliveries", village.rumorDeliveries);
        Profiler::Get().Gauge(village.id + ".resident_deaths", village.deaths);
        Profiler::Get().Gauge(village.id + ".resident_assaults", village.assaults);
    }
    // Includes dead residents' unlooted money; transfers must conserve this total.
    Profiler::Get().Gauge("society.money_total", money);
}

int VillageSociety::LocatedVillage(Vec2 position) const
{
    for (int v = 0; v < WorldLayout::VillageCount; ++v)
        if (Distance(position, villages[v].center) < WorldLayout::VillageRadius)
            return v;
    return -1;
}

VillageMoodStatistics VillageSociety::Statistics(int village,
                                                 const ActorCollection<Npc>& residents) const
{
    VillageMoodStatistics stats;
    int living = 0;
    for (const Npc& npc : residents)
    {
        if (npc.village != village)
            continue;
        if (npc.health <= 0 || !npc.IsActive())
        {
            ++stats.dead;
            continue;
        }
        ++living;
        if (npc.panicTime > 0 || npc.IsKnockedBack() || npc.activity == L"공포·도주")
            ++stats.fearful;
        else if (npc.wander.moving || npc.destinationVillage != npc.village ||
                 npc.activity == L"출근·귀향" || npc.activity == L"광장 이동" ||
                 npc.activity == L"경로 재탐색")
            ++stats.traveling;
        else if (npc.meeting || npc.activity == L"장터 교류")
            ++stats.socializing;
        else if (npc.activity == L"직업 활동" || npc.activity == L"마을 경계")
            ++stats.working;
        else
            ++stats.calm;
    }
    stats.security = 100 - villages[village].chaos;
    const int people = (std::max)(1, living + (village == 0 ? 2 : 0));
    stats.prosperity = (std::min)(50, villages[village].food * 5 / people) +
                       (std::min)(50, villages[village].treasury / people);
    return stats;
}

bool VillageSociety::SetMeeting(Npc& npc, bool value)
{
    if (npc.meeting == value)
        return true;
    int& reserved = m_MeetingSlots[npc.village];
    if (value && reserved >= 4)
        return false;
    reserved = (std::max)(0, reserved + (value ? 1 : -1));
    npc.meeting = value;
    return true;
}

Vec2 VillageSociety::MeetingPoint(const Npc& npc, int village) const
{
    const float angle = float(npc.GetId() % 97) * 2.3999632f;
    const float radius = 4.0f + float(npc.GetId() % 3) * 0.5f;
    return Vec2(villages[village].center.x + std::cos(angle) * radius,
                villages[village].center.y + std::sin(angle) * radius);
}
