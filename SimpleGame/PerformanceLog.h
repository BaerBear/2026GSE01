#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>

namespace prototype
{
    // Bounded producer queue: render thread never waits for disk I/O.
    class PerformanceLog
    {
    public:
        static PerformanceLog& Get();
        bool Initialize(const std::string& csvHeader);
        void Frame(std::string row);
        void Event(std::string message);
        void Shutdown();

        bool Enabled() const
        {
            return enabled.load();
        }

        std::uint64_t DroppedRows() const
        {
            return dropped.load();
        }

        ~PerformanceLog();

    private:
        struct Entry
        {
            bool event;
            std::string text;
        };

        std::mutex mutex;
        std::condition_variable wake;
        std::deque<Entry> pending;
        std::thread writer;
        std::atomic<bool> enabled{false};
        std::atomic<std::uint64_t> dropped{0};
        bool stopping = false;
        std::ofstream frames, events;
        std::wstring prefix;
        std::string header;
        unsigned part = 0;
        std::uint64_t bytes = 0;
        void Enqueue(bool event, std::string line);
        bool OpenPart();
        void WriteLoop();
    };
}
