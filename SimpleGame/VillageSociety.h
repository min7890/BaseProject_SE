#pragma once

#include "TutorialActors.h"
#include "WorldLayout.h"
#include "VillageStatistics.h"
#include <array>
#include <functional>

struct VillageState
{
    std::string id;
    std::wstring name;
    Vec2 center;
    int chaos = 0;
    int deaths = 0;
    int assaults = 0;
    int treasury = 400;
    int food = 80;
    int trades = 0;
    int rumorDeliveries = 0;
    std::vector<int> rumors;
};

struct SocialRumor
{
    std::string key;
    std::wstring text;
    int origin = 0;
};

class VillageSociety
{
  public:
    VillageSociety();
    void Reset(ActorCollection<Npc>& residents,
               std::function<bool(const Vec2&)> walkable,
               std::uint64_t navigationSignature);
    bool BuildNavigationStep();
    float NavigationProgress() const;
    void Update(float dt, ActorCollection<Npc>& residents);
    bool MoveTo(Npc& npc, Vec2 target, float dt);
    void UpdateResident(Npc& npc, float dt);
    void RecordAssault(Npc& victim, ActorCollection<Npc>& residents);
    void Announce(const std::string& key,
                  const std::wstring& text,
                  int village,
                  ActorCollection<Npc>& residents);
    const std::wstring& JobName(const Npc& npc) const;
    const std::wstring& PersonalityName(const Npc& npc) const;
    VillageMoodStatistics Statistics(int village, const ActorCollection<Npc>& residents) const;
    int LocatedVillage(Vec2 position) const;
    std::array<VillageState, WorldLayout::VillageCount> villages;
    std::vector<SocialRumor> rumors;

  private:
    bool SegmentClear(Vec2 a, Vec2 b) const;
    void PlanRoute(Npc& npc, Vec2 target);

    void Learn(Npc& npc, int rumor, int learnedAt);
    bool SetMeeting(Npc& npc, bool value);
    Vec2 MeetingPoint(const Npc& npc, int village) const;
    std::array<int, WorldLayout::VillageCount> m_MeetingSlots = {};
    bool LoadNavigation();
    void SaveNavigation() const;
    std::function<bool(const Vec2&)> m_Walkable;
    std::vector<unsigned char> m_Links;
    float m_SocialTime = 0.0f;
    int m_Transfers = 0;
    std::uint64_t m_NavigationSignature = 0;
    size_t m_NextNavigationCell = 0;
};
