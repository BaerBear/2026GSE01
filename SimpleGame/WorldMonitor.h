#pragma once

#include <memory>

namespace prototype
{
    class PrototypeWorld;

    // Read-only loopback service; workers never touch simulation objects.
    class WorldMonitor
    {
      public:
        WorldMonitor();
        ~WorldMonitor();
        WorldMonitor(const WorldMonitor&) = delete;
        WorldMonitor& operator=(const WorldMonitor&) = delete;
        bool Start();
        void Update(const PrototypeWorld& world);
        void Stop();

      private:
        struct State;
        std::unique_ptr<State> state;
    };
} // namespace prototype
