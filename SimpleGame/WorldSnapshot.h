#pragma once

#include <cstdint>
#include <string>

namespace prototype
{
    class PrototypeWorld;

    // Simulation-thread only. No file, socket or renderer access.
    std::string BuildWorldSnapshot(const PrototypeWorld& world, std::uint64_t sequence,
                                   std::int64_t capturedAtUnixMs);
} // namespace prototype
