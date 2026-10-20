#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
// winsock2 must precede windows.h; keep this order when formatting includes.
#include <winsock2.h>
#include <windows.h>
#include "WorldMonitor.h"
#include "PerformanceLog.h"
#include "WorldSnapshot.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>

#pragma comment(lib, "Ws2_32.lib")

namespace prototype
{
    namespace
    {
        constexpr unsigned short Port = 18765;
        using Clock = std::chrono::steady_clock;

        void Log(const std::string& text)
        {
            std::printf("[Monitor] %s\n", text.c_str());
            PerformanceLog::Get().Event("monitor " + text);
        }

        bool SendResponse(SOCKET socket, const char* status, const char* type,
                          const std::string& body)
        {
            std::string header = std::string("HTTP/1.1 ") + status + "\r\nContent-Type: " + type +
                                 "\r\nContent-Length: " + std::to_string(body.size()) +
                                 "\r\nCache-Control: no-store\r\nConnection: close\r\n"
                                 "X-Content-Type-Options: nosniff\r\n"
                                 "Cross-Origin-Resource-Policy: same-origin\r\n"
                                 "Content-Security-Policy: default-src 'self'; object-src 'none'; "
                                 "base-uri 'none'; frame-ancestors 'none'\r\n\r\n";
            const auto deadline = Clock::now() + std::chrono::seconds(3);
            const std::string* parts[] = {&header, &body};
            for (const auto* part : parts)
            {
                std::size_t offset = 0;
                while (offset < part->size())
                {
                    if (Clock::now() >= deadline)
                        return false;
                    const int size =
                        static_cast<int>((std::min)(part->size() - offset, std::size_t(65536)));
                    const int sent = send(socket, part->data() + offset, size, 0);
                    if (sent <= 0)
                        return false;
                    offset += sent;
                }
            }
            return true;
        }
    } // namespace

    struct WorldMonitor::State
    {
        SOCKET listener = INVALID_SOCKET;
        bool winsock = false;
        std::atomic<bool> running{false};
        std::thread worker;
        std::mutex mutex;
        std::shared_ptr<const std::string> latest;
        std::map<std::string, std::string> assets;
        Clock::time_point nextSnapshot{};
        std::uint64_t sequence = 0;

        void Handle(SOCKET client)
        {
            const DWORD timeout = 500;
            if (setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout),
                           sizeof(timeout)) == SOCKET_ERROR ||
                setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout),
                           sizeof(timeout)) == SOCKET_ERROR)
                return;
            std::string request;
            char buffer[1024];
            const auto deadline = Clock::now() + std::chrono::seconds(2);
            while (request.find("\r\n\r\n") == std::string::npos)
            {
                if (!running || request.size() >= 4096 || Clock::now() >= deadline)
                    return;
                const int count = recv(client, buffer, sizeof(buffer), 0);
                if (count <= 0)
                    return;
                request.append(buffer, count);
            }
            if (request.size() > 4096)
                return;
            std::istringstream lines(request);
            std::string method, path, version, line;
            if (!(lines >> method >> path >> version) || version != "HTTP/1.1")
                return;
            std::getline(lines, line);
            bool validHost = false;
            int hostCount = 0;
            while (std::getline(lines, line) && line != "\r")
            {
                const auto colon = line.find(':');
                if (colon == std::string::npos)
                    continue;
                std::string key = line.substr(0, colon);
                for (auto& character : key)
                    if (character >= 'A' && character <= 'Z')
                        character += 'a' - 'A';
                if (key != "host")
                    continue;
                ++hostCount;
                const auto begin = line.find_first_not_of(" \t", colon + 1);
                const auto end = line.find_last_not_of(" \t\r");
                const std::string host =
                    begin == std::string::npos ? "" : line.substr(begin, end - begin + 1);
                validHost = host == "127.0.0.1:18765" || host == "localhost:18765";
            }
            if (!validHost || hostCount != 1)
            {
                SendResponse(client, "403 Forbidden", "text/plain", "Loopback host required");
                return;
            }
            if (method != "GET")
            {
                SendResponse(client, "405 Method Not Allowed", "text/plain", "Read-only monitor");
                return;
            }
            if (path == "/state.json")
            {
                std::shared_ptr<const std::string> snapshot;
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    snapshot = latest;
                }
                if (snapshot)
                    SendResponse(client, "200 OK", "application/json; charset=utf-8", *snapshot);
                else
                    SendResponse(client, "503 Service Unavailable", "application/json",
                                 "{\"error\":\"waiting_for_world\"}");
                return;
            }
            if (path == "/" || path == "/index.html")
                path = "/index.html";
            const auto asset = assets.find(path);
            if (asset == assets.end())
            {
                SendResponse(client, "404 Not Found", "text/plain", "Not found");
                return;
            }
            const char* type =
                path == "/index.html" ? "text/html; charset=utf-8"
                : (path == "/monitor.js" || path == "/world-map.js")
                    ? "text/javascript; charset=utf-8"
                    : "text/css; charset=utf-8";
            SendResponse(client, "200 OK", type, asset->second);
        }

        void Serve()
        {
            while (running)
            {
                fd_set sockets;
                FD_ZERO(&sockets);
                FD_SET(listener, &sockets);
                timeval timeout{0, 100000};
                const int ready = select(0, &sockets, nullptr, nullptr, &timeout);
                if (ready == SOCKET_ERROR)
                {
                    Log("listener failed; monitoring stopped");
                    running = false;
                    break;
                }
                if (!ready)
                    continue;
                const SOCKET client = accept(listener, nullptr, nullptr);
                if (client == INVALID_SOCKET)
                    continue;
                try
                {
                    Handle(client);
                }
                catch (const std::exception& error)
                {
                    Log(std::string("request failed: ") + error.what());
                }
                closesocket(client);
            }
        }
    };

    WorldMonitor::WorldMonitor() : state(new State)
    {
    }

    WorldMonitor::~WorldMonitor()
    {
        Stop();
    }

    bool WorldMonitor::Start()
    {
        Stop();
        wchar_t executable[32768]{};
        const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
        if (!length || length >= 32768)
            return false;
        const std::wstring path(executable, length);
        const auto slash = path.find_last_of(L"\\/");
        if (slash == std::wstring::npos)
            return false;
        const auto directory = path.substr(0, slash + 1) + L"Monitor\\";
        for (const auto* name : {"index.html", "monitor.js", "world-map.js", "monitor.css"})
        {
            const std::string filename(name);
            std::ifstream file(directory + std::wstring(filename.begin(), filename.end()),
                               std::ios::binary | std::ios::ate);
            const auto size = file.tellg();
            if (!file || size <= 0 || size > 2 * 1024 * 1024)
            {
                Log("missing/invalid Monitor assets; rebuild to copy HTML/JS/CSS");
                return false;
            }
            file.seekg(0);
            state->assets["/" + filename] = std::string(std::istreambuf_iterator<char>(file), {});
        }
        WSADATA data{};
        const int startup = WSAStartup(MAKEWORD(2, 2), &data);
        if (startup != 0)
        {
            Log("WSAStartup failed: " + std::to_string(startup));
            return false;
        }
        state->winsock = true;
        state->listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        const BOOL exclusive = TRUE;
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(Port);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (state->listener == INVALID_SOCKET ||
            setsockopt(state->listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                       reinterpret_cast<const char*>(&exclusive),
                       sizeof(exclusive)) == SOCKET_ERROR ||
            bind(state->listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) ==
                SOCKET_ERROR ||
            listen(state->listener, 8) == SOCKET_ERROR)
        {
            Log("port 18765 unavailable; game continues. WSA=" + std::to_string(WSAGetLastError()));
            Stop();
            return false;
        }
        state->nextSnapshot = Clock::time_point{};
        state->running = true;
        try
        {
            state->worker = std::thread(
                [this]
                {
                    state->Serve();
                });
        }
        catch (const std::exception& error)
        {
            Log(std::string("worker startup failed: ") + error.what());
            Stop();
            return false;
        }
        Log("http://127.0.0.1:18765/ | JSON /state.json | interval=1s | read-only");
        return true;
    }

    void WorldMonitor::Update(const PrototypeWorld& world)
    {
        if (!state->running || Clock::now() < state->nextSnapshot)
            return;
        state->nextSnapshot = Clock::now() + std::chrono::seconds(1);
        const auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::system_clock::now().time_since_epoch())
                                   .count();
        try
        {
            const auto begin = Clock::now();
            auto snapshot = std::make_shared<const std::string>(
                BuildWorldSnapshot(world, ++state->sequence, timestamp));
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                state->latest = snapshot;
            }
            if (state->sequence == 1 || state->sequence % 10 == 0)
            {
                const auto micros =
                    std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - begin)
                        .count();
                PerformanceLog::Get().Event(
                    "monitor_snapshot sequence=" + std::to_string(state->sequence) + " bytes=" +
                    std::to_string(snapshot->size()) + " serialize_us=" + std::to_string(micros));
            }
        }
        catch (const std::exception& error)
        {
            Stop();
            Log(std::string("snapshot failed; game continues: ") + error.what());
        }
    }

    void WorldMonitor::Stop()
    {
        state->running = false;
        if (state->worker.joinable())
            state->worker.join();
        if (state->listener != INVALID_SOCKET)
        {
            closesocket(state->listener);
            state->listener = INVALID_SOCKET;
        }
        if (state->winsock)
        {
            WSACleanup();
            state->winsock = false;
        }
        state->latest.reset();
    }
} // namespace prototype
