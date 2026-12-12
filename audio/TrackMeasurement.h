#pragma once

#include <atomic>
#include <optional>

#include "TrackSource.h"
#include "TrimAnalyzer.h"

namespace reeltease::audio
{
// Reads a whole file once and measures its sample peak, RMS and integrated loudness. Nothing when `cancel` is raised;
// `valid` is false when the file could not be read to its end. Runs on a worker thread, never in the audio callback.
std::optional<TrackMeasurement> measureTrack(TrackId id, TrackSource& source, const std::atomic<bool>* cancel);
} // namespace reeltease::audio
