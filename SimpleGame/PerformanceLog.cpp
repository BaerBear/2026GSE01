#include "PerformanceLog.h"
#include "RuntimeFiles.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <chrono>
#include <cstdio>
#include <cwchar>
#include <utility>

namespace prototype
{
    PerformanceLog& PerformanceLog::Get()
    {
        static PerformanceLog log;
        return log;
    }

    PerformanceLog::~PerformanceLog()
    {
        Shutdown();
    }

    bool PerformanceLog::Initialize(const std::string& csvHeader)
    {
        Shutdown();
        const auto directory = RuntimeDirectory(L"performance_logs");
        if (directory.empty())
        {
            std::fprintf(stderr,
                         "[PerfLog] Cannot create performance_logs; console remains available.\n");
            return false;
        }
        SYSTEMTIME time{};
        GetSystemTime(&time);
        wchar_t name[128]{};
        std::swprintf(name,
                      128,
                      L"session_%04u%02u%02u_%02u%02u%02u_%03u_pid%lu",
                      unsigned(time.wYear),
                      unsigned(time.wMonth),
                      unsigned(time.wDay),
                      unsigned(time.wHour),
                      unsigned(time.wMinute),
                      unsigned(time.wSecond),
                      unsigned(time.wMilliseconds),
                      GetCurrentProcessId());
        prefix = directory + L"\\" + name;
        header = csvHeader;
        part = 0;
        dropped = 0;
        stopping = false;
        events.open((prefix + L"_events.log").c_str(), std::ios::out | std::ios::trunc);
        if (!OpenPart() || !events)
        {
            frames.close();
            events.close();
            std::fprintf(stderr, "[PerfLog] Cannot open log files; console remains available.\n");
            return false;
        }
        events
            << "schema=3 renderer=ordered_canvas_and_gpu_skinning cache=primitive_and_model_meshes\n"
               "time=UTC frame_timing=CPU_wall_not_GPU queue_limit=8192 rotation_bytes=33554432\n";
        enabled = true;
        try
        {
            writer = std::thread(&PerformanceLog::WriteLoop, this);
        }
        catch (...)
        {
            enabled = false;
            frames.close();
            events.close();
            std::fprintf(stderr, "[PerfLog] Writer unavailable; console remains available.\n");
            return false;
        }
        return true;
    }

    bool PerformanceLog::OpenPart()
    {
        if (frames.is_open())
        {
            frames.close();
            if (!frames)
                return false;
        }
        frames.clear();
        frames.open((prefix + L"_frames_" + std::to_wstring(part++) + L".csv").c_str(),
                    std::ios::out | std::ios::trunc);
        frames << header << '\n';
        bytes = header.size() + 1;
        return bool(frames);
    }

    void PerformanceLog::Enqueue(bool event, std::string line)
    {
        if (!enabled)
            return;
        for (auto& c : line)
            if (c == '\n' || c == '\r')
                c = ' ';
        std::lock_guard<std::mutex> lock(mutex);
        if (stopping || !enabled)
            return;
        if (pending.size() >= 8192)
        {
            ++dropped;
            return;
        }
        pending.push_back({event, std::move(line)});
        if (pending.size() >= 120)
            wake.notify_one();
    }

    void PerformanceLog::Frame(std::string row)
    {
        Enqueue(false, std::move(row));
    }

    void PerformanceLog::Event(std::string message)
    {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::system_clock::now().time_since_epoch())
                            .count();
        Enqueue(true, std::to_string(ms) + " " + message);
    }

    void PerformanceLog::WriteLoop()
    {
        for (;;)
        {
            std::deque<Entry> batch;
            bool finish;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait_for(lock,
                              std::chrono::seconds(1),
                              [&]
                              {
                                  return stopping || pending.size() >= 120;
                              });
                batch.swap(pending);
                finish = stopping;
            }
            for (const auto& entry : batch)
            {
                if (!entry.event && bytes + entry.text.size() + 1 > 32u * 1024u * 1024u)
                    if (!OpenPart())
                        break;
                if (entry.event)
                    events << entry.text << '\n';
                else
                {
                    frames << entry.text << '\n';
                    bytes += entry.text.size() + 1;
                }
                // Do not let rotation clear a failed write and hide lost rows.
                if (!frames || !events)
                    break;
            }
            frames.flush();
            events.flush();
            if (!frames || !events)
            {
                enabled = false;
                std::fprintf(stderr, "[PerfLog] Disk write failed; file logging stopped.\n");
                break;
            }
            if (finish)
            {
                events << "shutdown dropped_rows_total=" << dropped.load() << '\n';
                events.flush();
                break;
            }
        }
    }

    void PerformanceLog::Shutdown()
    {
        enabled = false;
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_one();
        if (writer.joinable())
            writer.join();
        frames.close();
        events.close();
        frames.clear();
        events.clear();
        pending.clear();
    }
}
