#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>

// Main-thread metric collection; only the bounded log writer runs on a worker.
class Profiler
{
  public:
    using Clock = std::chrono::steady_clock;
    static Profiler& Get();
    ~Profiler();
    void AddTime(const std::string& name, double milliseconds);
    void Count(const std::string& name, double value = 1);
    void Gauge(const std::string& name, double value);
    void Frame(std::uint64_t id, double fps, int width, int height);
    void GPU(std::uint64_t frame, double world, double post, double ui);
    void Metadata(const std::string& gpu, const std::string& version, bool timerQueries);
    void SetScene(const char* scene);
    bool Detailed() const;
    void ToggleDetail();
    void ToggleConsole();
    void Stop();

  private:
    Profiler();

    struct Timing
    {
        double total = 0;
        double maximum = 0;
        std::uint64_t calls = 0;
    };

    void Enqueue(std::string line);
    void Writer();
    void SampleProcess();
    std::string Prefix(const char* type) const;
    std::map<std::string, Timing> m_Timings;
    std::map<std::string, double> m_Counters;
    std::map<std::string, double> m_Gauges;
    std::string m_Session;
    std::string m_Scene = "startup";
    Clock::time_point m_PreviousFrame;
    Clock::time_point m_PreviousProcessSample;
    std::uint64_t m_PreviousProcessTime = 0;
    bool m_HasProcessSample = false;
    bool m_HasFrame = false;
    bool m_Detailed = false;
    std::atomic<bool> m_Console{true};
    std::atomic<std::uint64_t> m_Dropped{0};
    std::atomic<std::uint64_t> m_FileErrors{0};
    std::atomic<std::uint64_t> m_WriterMicros{0};
    std::mutex m_Mutex;
    std::condition_variable m_Ready;
    std::deque<std::string> m_Queue;
    bool m_Stop = false;
    std::thread m_Writer;
};

class ProfileScope
{
  public:
    explicit ProfileScope(const char* name, bool enabled = true);
    ~ProfileScope();

  private:
    const char* m_Name;
    bool m_Enabled;
    Profiler::Clock::time_point m_Start;
};

#define PROFILE_JOIN_IMPL(a, b) a##b
#define PROFILE_JOIN(a, b) PROFILE_JOIN_IMPL(a, b)
#define PROFILE_SCOPE(name) ProfileScope PROFILE_JOIN(profileScope_, __LINE__)(name)
