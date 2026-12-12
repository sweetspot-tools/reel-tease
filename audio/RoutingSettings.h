#pragma once

#include <optional>
#include <string>

#include "DeviceRouting.h"

namespace reeltease::audio
{
// Routing as the user chose it, stored by device and channel names (never by index).
struct StoredRouting
{
    SavedMapping output;
    std::optional<SavedMapping> returnInput;
    double sampleRate = 48000.0;
    bool operator==(const StoredRouting&) const = default;
};

std::string routingToJson(const StoredRouting& routing);
// Nothing for text that is not a valid routing file; never throws.
std::optional<StoredRouting> routingFromJson(const std::string& json);
} // namespace reeltease::audio
