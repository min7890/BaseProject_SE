#include "stdafx.h"
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <Windows.h>
#include <shellapi.h>
#pragma comment(lib, "Ws2_32.lib")
#pragma comment(lib, "Shell32.lib")
#include "WorldMonitor.h"
#include "Profiler.h"
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <locale>
#include <sstream>
#include <utility>

namespace
{
std::string UTF8(const std::wstring& value)
{
    if (value.empty())
        return {};
    const int size = WideCharToMultiByte(
        CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    std::string result(size, '\0');
    if (size > 0)
        WideCharToMultiByte(CP_UTF8,
                            0,
                            value.data(),
                            static_cast<int>(value.size()),
                            &result[0],
                            size,
                            nullptr,
                            nullptr);
    return result;
}

std::string Quote(const std::string& value)
{
    std::ostringstream out;
    out << '"';
    for (unsigned char c : value)
    {
        if (c == '"' || c == '\\')
            out << '\\' << char(c);
        else if (c < 32)
            out << "\\u00" << std::hex << std::setw(2) << std::setfill('0') << int(c);
        else
            out << char(c);
    }
    out << '"';
    return out.str();
}

std::string Quote(const std::wstring& value)
{
    return Quote(UTF8(value));
}

std::int64_t EpochMilliseconds()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

void Number(std::ostream& out, float value)
{
    if (std::isfinite(value))
        out << value;
    else
        out << "null";
}

void WriteScene(std::ostream& out, const MonitorScene& scene, const std::string& activeScene)
{
    unsigned npcs = 0, present = 0, mobs = 0, livingMobs = 0, wildlife = 0, livingWildlife = 0;
    for (const auto& entity : scene.entities)
    {
        if (entity.kind == "npc")
        {
            ++npcs;
            if (entity.alive && entity.active && entity.present)
                ++present;
        }
        else if (entity.kind == "monster")
        {
            ++mobs;
            if (entity.alive && entity.active)
                ++livingMobs;
        }
        else if (entity.kind == "wildlife")
        {
            ++wildlife;
            if (entity.alive && entity.active)
                ++livingWildlife;
        }
    }
    out << "{\"id\":" << Quote(scene.id) << ",\"name\":" << Quote(scene.name)
        << ",\"active\":" << (scene.id == activeScene ? "true" : "false") << ",\"paused\":"
        << (scene.paused || (scene.id != activeScene && !scene.backgroundSimulation) ? "true"
                                                                                     : "false")
        << ",\"objective\":" << Quote(scene.objective) << ",\"counts\":{\"npc_total\":" << npcs
        << ",\"npc_present\":" << present << ",\"monster_total\":" << mobs
        << ",\"monster_alive\":" << livingMobs << ",\"wildlife_total\":" << wildlife
        << ",\"wildlife_alive\":" << livingWildlife << "},\"settlements\":[";
    bool comma = false;
    for (const auto& settlement : scene.settlements)
    {
        if (comma)
            out << ',';
        comma = true;
        unsigned population = 0;
        for (const auto& entity : scene.entities)
            if (entity.kind == "npc" && entity.alive && entity.active &&
                entity.settlement == settlement.id)
                ++population;
        out << "{\"id\":" << Quote(settlement.id) << ",\"name\":" << Quote(settlement.name)
            << ",\"kind\":" << Quote(settlement.kind) << ",\"population\":" << population
            << ",\"population_source\":\"registered_actors\",\"mood\":" << Quote(settlement.mood)
            << ",\"disposition\":" << Quote(settlement.disposition)
            << ",\"state_source\":" << Quote(settlement.stateSource)
            << ",\"chaos\":" << settlement.chaos
            << ",\"resident_deaths\":" << settlement.residentDeaths
            << ",\"resident_assaults\":" << settlement.residentAssaults
            << ",\"treasury\":" << settlement.treasury << ",\"food\":" << settlement.food
            << ",\"trades\":" << settlement.trades << ",\"rumors\":[";
        bool rumorComma = false;
        for (const auto& rumor : settlement.rumors)
        {
            if (rumorComma)
                out << ',';
            rumorComma = true;
            out << Quote(rumor);
        }
        out << "]";
        out << ",\"rumor_deliveries\":" << settlement.rumorDeliveries;
        if (settlement.hasMoodStatistics)
        {
            const VillageMoodStatistics& mood = settlement.moodStatistics;
            out << ",\"mood_statistics\":{\"calm\":" << mood.calm << ",\"working\":" << mood.working
                << ",\"socializing\":" << mood.socializing << ",\"traveling\":" << mood.traveling
                << ",\"fearful\":" << mood.fearful << ",\"unobserved\":" << mood.unobserved
                << ",\"dead\":" << mood.dead << ",\"security\":" << mood.security
                << ",\"prosperity\":" << mood.prosperity << "}";
        }
        out << "}";
    }
    out << "],\"entities\":[";
    comma = false;
    for (const auto& entity : scene.entities)
    {
        if (comma)
            out << ',';
        comma = true;
        out << "{\"id\":" << Quote(entity.id) << ",\"name\":" << Quote(entity.name)
            << ",\"kind\":" << Quote(entity.kind) << ",\"role\":" << Quote(entity.role)
            << ",\"personality\":" << Quote(entity.personality)
            << ",\"state\":" << Quote(entity.state)
            << ",\"settlement_id\":" << Quote(entity.settlement) << ",\"health\":";
        if (entity.health < 0)
            out << "null";
        else
            out << entity.health;
        out << ",\"max_health\":";
        if (entity.maxHealth < 0)
            out << "null";
        else
            out << entity.maxHealth;
        out << ",\"mana\":";
        if (entity.mana < 0)
            out << "null";
        else
            Number(out, entity.mana);
        out << ",\"max_mana\":";
        if (entity.maxMana < 0)
            out << "null";
        else
            Number(out, entity.maxMana);
        out << ",\"coins\":" << (entity.coins < 0 ? "null" : std::to_string(entity.coins))
            << ",\"attack_power\":"
            << (entity.attackPower < 0 ? "null" : std::to_string(entity.attackPower))
            << ",\"defense\":" << (entity.defense < 0 ? "null" : std::to_string(entity.defense))
            << ",\"cargo\":" << entity.cargo << ",\"destination\":" << Quote(entity.destination)
            << ",\"rumors\":[";
        bool rumorComma = false;
        for (const auto& rumor : entity.rumors)
        {
            if (rumorComma)
                out << ',';
            rumorComma = true;
            out << Quote(rumor);
        }
        out << "],\"alive\":" << (entity.alive ? "true" : "false")
            << ",\"active\":" << (entity.active ? "true" : "false")
            << ",\"present\":" << (entity.present ? "true" : "false")
            << ",\"visible\":" << (entity.visible ? "true" : "false")
            << ",\"knocked_back\":" << (entity.knockedBack ? "true" : "false")
            << ",\"position\":{\"x\":";
        Number(out, entity.position.x);
        out << ",\"y\":";
        Number(out, entity.position.y);
        out << "}}";
    }
    out << "]}";
}

bool SendAll(SOCKET client, const std::string& response)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    std::size_t offset = 0;
    while (offset < response.size() && std::chrono::steady_clock::now() < deadline)
    {
        const int count =
            send(client, response.data() + offset, static_cast<int>(response.size() - offset), 0);
        if (count <= 0)
            return false;
        offset += count;
    }
    return offset == response.size();
}
} // namespace

WorldMonitor::~WorldMonitor()
{
    Stop();
}

MonitorEntity DescribeMonitorActor(const Actor& actor,
                                   const std::string& scene,
                                   const std::wstring& name,
                                   const std::string& kind,
                                   const std::wstring& state)
{
    MonitorEntity entity;
    entity.id = scene + ":" + std::to_string(actor.GetId());
    entity.name = name;
    entity.kind = kind;
    entity.state = state;
    entity.position = actor.GetWorldPosition();
    entity.active = actor.IsActive();
    entity.visible = actor.IsVisible();
    entity.knockedBack = actor.IsKnockedBack();
    return entity;
}

bool WorldMonitor::Start()
{
    if (!m_Stop)
        return true;
    Stop();
    m_Resources.clear();
    m_Sequence = 0;
    m_Requests = 0;
    m_TransportErrors = 0;
    m_State = "{\"schema_version\":1,\"type\":\"waiting\"}";
    // Resources use the same project working directory as the existing shader files.
    const char* names[] = {"index.html", "style.css", "model.js", "app.js"};
    const char* mimes[] = {"text/html", "text/css", "text/javascript", "text/javascript"};
    for (int i = 0; i < 4; ++i)
    {
        std::ifstream input(std::string("Monitor/") + names[i], std::ios::binary);
        if (!input)
        {
            std::cerr << "WorldMonitor: missing Monitor/" << names[i] << '\n';
            return false;
        }
        std::string body((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        if (body.size() > 1024 * 1024)
            return false;
        m_Resources[std::string("/") + names[i]] = {mimes[i], std::move(body)};
    }
    WSADATA data = {};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
        return false;
    m_WinsockReady = true;
    char option[16] = {};
    if (GetEnvironmentVariableA("RPG_MONITOR_PORT", option, sizeof(option)))
    {
        char* end = nullptr;
        const long port = std::strtol(option, &end, 10);
        if (end && *end == 0 && port >= 1024 && port <= 65535)
            m_Port = static_cast<unsigned short>(port);
    }
    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET)
    {
        Stop();
        return false;
    }
    m_Listener = static_cast<std::uintptr_t>(listener);
    BOOL exclusive = TRUE;
    setsockopt(listener,
               SOL_SOCKET,
               SO_EXCLUSIVEADDRUSE,
               reinterpret_cast<const char*>(&exclusive),
               sizeof(exclusive));
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(m_Port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR ||
        listen(listener, 8) == SOCKET_ERROR)
    {
        std::cerr << "WorldMonitor: localhost port " << m_Port << " unavailable, Winsock error "
                  << WSAGetLastError() << '\n';
        Stop();
        return false;
    }
    m_Session = std::to_string(EpochMilliseconds()) + "_" + std::to_string(GetCurrentProcessId());
    m_NextPublish = std::chrono::steady_clock::now();
    m_Stop = false;
    m_Worker = std::thread(&WorldMonitor::Serve, this);
    std::cout << "WorldMonitor: http://127.0.0.1:" << m_Port << "/ (F5 opens dashboard)\n";
    return true;
}

void WorldMonitor::Stop()
{
    m_Stop = true;
    if (m_Worker.joinable())
        m_Worker.join();
    if (m_Listener != static_cast<std::uintptr_t>(-1))
    {
        closesocket(static_cast<SOCKET>(m_Listener));
        m_Listener = static_cast<std::uintptr_t>(-1);
    }
    if (m_WinsockReady)
    {
        WSACleanup();
        m_WinsockReady = false;
    }
}

bool WorldMonitor::IsDue() const
{
    return !m_Stop && std::chrono::steady_clock::now() >= m_NextPublish;
}

void WorldMonitor::Publish(const std::string& activeScene, const std::vector<MonitorScene>& scenes)
{
    if (m_Stop)
        return;
    PROFILE_SCOPE("monitor.serialize_publish");
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(3)
        << "{\"schema_version\":1,\"type\":\"world_snapshot\",\"session\":" << Quote(m_Session)
        << ",\"sequence\":" << ++m_Sequence << ",\"generated_at_ms\":" << EpochMilliseconds()
        << ",\"publish_interval_ms\":500,\"active_scene\":" << Quote(activeScene)
        << ",\"transport\":{\"requests_total\":" << m_Requests.load()
        << ",\"errors_total\":" << m_TransportErrors.load() << "},\"scenes\":[";
    bool comma = false;
    for (const auto& scene : scenes)
    {
        if (comma)
            out << ',';
        comma = true;
        WriteScene(out, scene, activeScene);
    }
    out << "]}";
    std::string serialized = out.str();
    Profiler::Get().Gauge("monitor_snapshot_bytes", double(serialized.size()));
    Profiler::Get().Gauge("monitor_requests_total", double(m_Requests.load()));
    Profiler::Get().Gauge("monitor_transport_errors_total", double(m_TransportErrors.load()));
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_State = std::move(serialized);
    }
    m_NextPublish = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
}

void WorldMonitor::OpenBrowser() const
{
    if (m_Stop)
        return;
    const std::wstring url = L"http://127.0.0.1:" + std::to_wstring(m_Port) + L"/";
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void WorldMonitor::Serve()
{
    const SOCKET listener = static_cast<SOCKET>(m_Listener);
    while (!m_Stop)
    {
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(listener, &ready);
        timeval timeout = {0, 100000};
        const int selected = select(0, &ready, nullptr, nullptr, &timeout);
        if (selected == SOCKET_ERROR)
        {
            ++m_TransportErrors;
            break;
        }
        if (selected == 0)
            continue;
        SOCKET client = accept(listener, nullptr, nullptr);
        if (client == INVALID_SOCKET)
        {
            ++m_TransportErrors;
            continue;
        }
        DWORD ioTimeout = 250;
        setsockopt(client,
                   SOL_SOCKET,
                   SO_RCVTIMEO,
                   reinterpret_cast<const char*>(&ioTimeout),
                   sizeof(ioTimeout));
        setsockopt(client,
                   SOL_SOCKET,
                   SO_SNDTIMEO,
                   reinterpret_cast<const char*>(&ioTimeout),
                   sizeof(ioTimeout));
        std::string request;
        char buffer[1024];
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
        while (request.find("\r\n\r\n") == std::string::npos && request.size() < 4096 && !m_Stop &&
               std::chrono::steady_clock::now() < deadline)
        {
            const int size = recv(client, buffer, sizeof(buffer), 0);
            if (size <= 0)
                break;
            request.append(buffer, size);
        }
        std::istringstream firstLine(request.substr(0, request.find("\r\n")));
        std::string method, path, version;
        firstLine >> method >> path >> version;
        path = path.substr(0, path.find('?'));
        std::string status = "200 OK", mime = "application/json", body;
        if (request.find("\r\n\r\n") == std::string::npos || version.compare(0, 5, "HTTP/") != 0)
        {
            status = "400 Bad Request";
            body = "{\"error\":\"invalid_request\"}";
        }
        else if (method != "GET")
        {
            status = "405 Method Not Allowed";
            body = "{\"error\":\"read_only\"}";
        }
        else if (path == "/api/state")
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            body = m_State;
        }
        else
        {
            if (path == "/")
                path = "/index.html";
            const auto resource = m_Resources.find(path);
            if (resource == m_Resources.end())
            {
                status = "404 Not Found";
                body = "{\"error\":\"not_found\"}";
            }
            else
            {
                mime = resource->second.mime;
                body = resource->second.body;
            }
        }
        ++m_Requests;
        const std::string response =
            "HTTP/1.1 " + status + "\r\nContent-Type: " + mime +
            "; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\n"
            "X-Content-Type-Options: nosniff\r\nAllow: GET\r\nContent-Length: " +
            std::to_string(body.size()) + "\r\n\r\n" + body;
        if (!SendAll(client, response))
            ++m_TransportErrors;
        closesocket(client);
    }
    m_Stop = true;
}
