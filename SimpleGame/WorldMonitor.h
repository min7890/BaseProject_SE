#pragma once

#include "Actor.h"
#include "VillageStatistics.h"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct MonitorEntity
{
    std::string id;
    std::wstring name;
    std::string kind;
    std::wstring role;
    std::wstring personality;
    std::wstring state;
    std::string settlement;
    Vec2 position;
    int health = -1;
    int maxHealth = -1;
    float mana = -1;
    float maxMana = -1;
    int coins = -1;
    int attackPower = -1;
    int defense = -1;
    int cargo = 0;
    std::wstring destination;
    std::vector<std::wstring> rumors;
    bool alive = true;
    bool active = true;
    bool present = true;
    bool visible = true;
    bool knockedBack = false;
};

struct MonitorSettlement
{
    std::string id;
    std::wstring name;
    std::string kind = "village";
    std::wstring mood;
    std::wstring disposition;
    std::string stateSource;
    int chaos = 0;
    int residentDeaths = 0;
    int residentAssaults = 0;
    int treasury = 0;
    int food = 0;
    int trades = 0;
    int rumorDeliveries = 0;
    bool hasMoodStatistics = false;
    VillageMoodStatistics moodStatistics;
    std::vector<std::wstring> rumors;
};

struct MonitorScene
{
    std::string id;
    std::wstring name;
    std::wstring objective;
    bool paused = false;
    bool backgroundSimulation = false;
    std::vector<MonitorEntity> entities;
    std::vector<MonitorSettlement> settlements;
};

MonitorEntity DescribeMonitorActor(const Actor& actor,
                                   const std::string& scene,
                                   const std::wstring& name,
                                   const std::string& kind,
                                   const std::wstring& state);

// Captured on the game thread. The HTTP worker reads serialized copies only.
class WorldMonitor
{
  public:
    ~WorldMonitor();
    bool Start();
    void Stop();
    bool IsDue() const;
    void Publish(const std::string& activeScene, const std::vector<MonitorScene>& scenes);
    void OpenBrowser() const;

  private:
    struct Resource
    {
        std::string mime;
        std::string body;
    };

    void Serve();
    std::atomic<bool> m_Stop{true};
    std::atomic<std::uint64_t> m_Requests{0};
    std::atomic<std::uint64_t> m_TransportErrors{0};
    std::thread m_Worker;
    std::uintptr_t m_Listener = static_cast<std::uintptr_t>(-1);
    bool m_WinsockReady = false;
    unsigned short m_Port = 8765;
    std::string m_Session;
    std::uint64_t m_Sequence = 0;
    std::chrono::steady_clock::time_point m_NextPublish;
    std::map<std::string, Resource> m_Resources;
    mutable std::mutex m_Mutex;
    std::string m_State = "{\"schema_version\":1,\"type\":\"waiting\"}";
};
