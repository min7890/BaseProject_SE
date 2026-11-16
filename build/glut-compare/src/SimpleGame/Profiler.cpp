#include "stdafx.h"
#include "Profiler.h"
#include <Windows.h>
#include <Psapi.h>
#pragma comment(lib, "Psapi.lib")
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale>
#include <sstream>

namespace
{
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
} // namespace

Profiler& Profiler::Get()
{
    static Profiler instance;
    return instance;
}

Profiler::Profiler()
{
    SYSTEMTIME time;
    GetLocalTime(&time);
    std::ostringstream name;
    name << time.wYear << '_' << time.wMonth << '_' << time.wDay << '_' << time.wHour << '_'
         << time.wMinute << '_' << time.wSecond << '_' << GetCurrentProcessId();
    m_Session = name.str();
    char option[8] = {};
    if (GetEnvironmentVariableA("RPG_PROFILE_CONSOLE", option, sizeof(option)))
        m_Console = option[0] != '0';
    if (GetEnvironmentVariableA("RPG_PROFILE_DETAIL", option, sizeof(option)))
        m_Detailed = option[0] == '1';
    m_Writer = std::thread(&Profiler::Writer, this);
}

Profiler::~Profiler()
{
    Stop();
}

void Profiler::Stop()
{
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (m_Stop)
            return;
    }
    // Final pending GPU queries are not waited on during shutdown.
    Enqueue(Prefix("end") + ",\"dropped_records_total\":" + std::to_string(m_Dropped.load()) +
            ",\"file_errors_total\":" + std::to_string(m_FileErrors.load()) +
            ",\"gpu_pending_at_shutdown\":" + std::to_string(m_Gauges["gpu_pending_at_shutdown"]) +
            "}");
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Stop = true;
    }
    m_Ready.notify_one();
    if (m_Writer.joinable())
        m_Writer.join();
}

void Profiler::AddTime(const std::string& name, double ms)
{
    Timing& timing = m_Timings[name];
    timing.total += ms;
    timing.maximum = (std::max)(timing.maximum, ms);
    ++timing.calls;
}

void Profiler::Count(const std::string& name, double value)
{
    m_Counters[name] += value;
}

void Profiler::Gauge(const std::string& name, double value)
{
    m_Gauges[name] = value;
}

void Profiler::SetScene(const char* scene)
{
    m_Scene = scene;
}

bool Profiler::Detailed() const
{
    return m_Detailed;
}

void Profiler::ToggleDetail()
{
    m_Detailed = !m_Detailed;
}

void Profiler::ToggleConsole()
{
    m_Console = !m_Console.load();
}

std::string Profiler::Prefix(const char* type) const
{
    return "{\"schema\":1,\"session\":" + Quote(m_Session) + ",\"type\":" + Quote(type);
}

void Profiler::Metadata(const std::string& gpu, const std::string& version, bool timers)
{
    Enqueue(
        Prefix("session") + ",\"gpu\":" + Quote(gpu) + ",\"opengl\":" + Quote(version) +
#ifdef _DEBUG
        ",\"build\":\"debug\"" +
#else
        ",\"build\":\"release\"" +
#endif
        ",\"gpu_timer_supported\":" + (timers ? "true" : "false") +
        ",\"cpu_timings\":\"inclusive_ms\",\"file_rotation_bytes\":16777216,\"retained_parts\":8}");
}

void Profiler::Frame(std::uint64_t id, double fps, int width, int height)
{
    const auto start = Clock::now();
    SampleProcess();
    const bool hadFrame = m_HasFrame;
    const double interval =
        m_HasFrame ? std::chrono::duration<double, std::milli>(start - m_PreviousFrame).count() : 0;
    m_PreviousFrame = start;
    m_HasFrame = true;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(4) << Prefix("frame") << ",\"frame\":" << id
        << ",\"scene\":" << Quote(m_Scene) << ",\"fps_1s\":";
    if (fps > 0)
        out << fps;
    else
        out << "null";
    out << ",\"frame_interval_ms\":";
    if (hadFrame)
        out << interval;
    else
        out << "null";
    out << ",\"includes_startup\":" << (id == 1 ? "true" : "false") << ",\"width\":" << width
        << ",\"height\":" << height << ",\"detailed\":" << (m_Detailed ? "true" : "false")
        << ",\"console_enabled\":" << (m_Console ? "true" : "false")
        << ",\"dropped_records_total\":" << m_Dropped.load()
        << ",\"file_errors_total\":" << m_FileErrors.load()
        << ",\"writer_wall_us_total\":" << m_WriterMicros.load() << ",\"cpu\":{";
    bool comma = false;
    for (const auto& entry : m_Timings)
    {
        if (comma)
            out << ',';
        comma = true;
        out << Quote(entry.first) << ":{\"ms\":" << entry.second.total
            << ",\"max_ms\":" << entry.second.maximum << ",\"calls\":" << entry.second.calls << '}';
    }
    out << "},\"counters\":{";
    comma = false;
    for (const auto& entry : m_Counters)
    {
        if (comma)
            out << ',';
        comma = true;
        out << Quote(entry.first) << ':' << entry.second;
    }
    out << "},\"gauges\":{";
    comma = false;
    for (const auto& entry : m_Gauges)
    {
        if (comma)
            out << ',';
        comma = true;
        out << Quote(entry.first) << ':' << entry.second;
    }
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        out << "},\"logger_queue_records\":" << m_Queue.size() << '}';
    }
    m_Timings.clear();
    m_Counters.clear();
    Enqueue(out.str());
    // Report serialization/enqueue overhead in the next record, never recursively profile logging.
    AddTime("profiler.previous_record_ms",
            std::chrono::duration<double, std::milli>(Clock::now() - start).count());
}

void Profiler::GPU(std::uint64_t frame, double world, double post, double ui)
{
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(4) << Prefix("gpu") << ",\"frame\":" << frame
        << ",\"world_ms\":" << world << ",\"post_ms\":" << post << ",\"ui_ms\":" << ui << '}';
    Enqueue(out.str());
}

void Profiler::SampleProcess()
{
    const auto now = Clock::now();
    if (m_HasProcessSample && now - m_PreviousProcessSample < std::chrono::seconds(1))
        return;
    PROCESS_MEMORY_COUNTERS_EX memory = {};
    memory.cb = sizeof(memory);
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
                             sizeof(memory)))
    {
        Gauge("process_working_set_bytes", double(memory.WorkingSetSize));
        Gauge("process_private_bytes", double(memory.PrivateUsage));
    }
    else
        Count("process_memory_sample_errors");
    FILETIME creation, exit, kernel, user;
    if (GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user))
    {
        const std::uint64_t ticks = (std::uint64_t(kernel.dwHighDateTime) << 32) +
                                    kernel.dwLowDateTime +
                                    (std::uint64_t(user.dwHighDateTime) << 32) + user.dwLowDateTime;
        Gauge("process_cpu_ms_total", ticks / 10000.0);
        if (m_HasProcessSample)
        {
            const double wall =
                std::chrono::duration<double>(now - m_PreviousProcessSample).count();
            Gauge("process_cpu_percent_one_core",
                  (ticks - m_PreviousProcessTime) / 100000.0 / wall);
        }
        m_PreviousProcessTime = ticks;
        m_PreviousProcessSample = now;
        m_HasProcessSample = true;
    }
    else
        Count("process_cpu_sample_errors");
}

void Profiler::Enqueue(std::string line)
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    if (m_Stop || m_Queue.size() >= 512)
    {
        ++m_Dropped;
        return;
    }
    m_Queue.push_back(std::move(line));
    m_Ready.notify_one();
}

void Profiler::Writer()
{
    CreateDirectoryW(L"Logs", nullptr);
    std::ofstream file;
    unsigned part = 0;
    std::uint64_t bytes = 0;
    auto open = [&]()
    {
        if (file.is_open())
            file.close();
        file.clear();
        std::string path = "Logs/profile_" + m_Session + "_" + std::to_string(part % 8) + ".jsonl";
        file.open(path, std::ios::binary | std::ios::trunc);
        bytes = 0;
        if (!file)
        {
            ++m_FileErrors;
            std::cerr << "Profiler: cannot write " << path << '\n';
        }
    };
    open();
    auto flushed = Clock::now();
    for (;;)
    {
        std::string line;
        {
            std::unique_lock<std::mutex> lock(m_Mutex);
            m_Ready.wait(lock,
                         [this]()
                         {
                             return m_Stop || !m_Queue.empty();
                         });
            if (m_Stop && m_Queue.empty())
                break;
            line = std::move(m_Queue.front());
            m_Queue.pop_front();
        }
        auto start = Clock::now();
        if (bytes + line.size() + 1 > 16 * 1024 * 1024)
        {
            ++part;
            open();
        }
        if (file)
        {
            file << line << '\n';
            bytes += line.size() + 1;
            if (!file)
                ++m_FileErrors;
        }
        if (m_Console)
            std::cout << line << '\n';
        if (Clock::now() - flushed >= std::chrono::seconds(1))
        {
            if (file)
                file.flush();
            if (m_Console)
                std::cout.flush();
            flushed = Clock::now();
        }
        m_WriterMicros.fetch_add(static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count()));
    }
    if (file)
        file.flush();
    std::cout.flush();
}

ProfileScope::ProfileScope(const char* name, bool enabled) : m_Name(name), m_Enabled(enabled)
{
    if (enabled)
        m_Start = Profiler::Clock::now();
}

ProfileScope::~ProfileScope()
{
    if (m_Enabled)
        Profiler::Get().AddTime(
            m_Name,
            std::chrono::duration<double, std::milli>(Profiler::Clock::now() - m_Start).count());
}
