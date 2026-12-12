#pragma once

// The signals of a calibration, as a deterministic description (CalibrationSequence) and a renderer. Nothing here
// plays anything: the protocol decides when samples may be emitted. Levels start low; every segment above the
// low-level ceiling is flagged so the protocol can ask the user before it. Left and right are separate segments, so a
// tone sent to one channel leaves the other exactly silent.

#include <cstdint>
#include <string>
#include <vector>

namespace reeltease::calibration
{
inline constexpr double kLowLevelCeilingDbfs = -30.0; // up to here no confirmation is needed
inline constexpr double kRampSeconds = 0.010;         // raised-cosine edges on every tone
inline constexpr double kReferenceHz = 1000.0;

enum class SegmentKind
{
    Silence,       // noise floor measurement, or a gap
    Marker,        // identifiable chirp; the sequence's fingerprint, used to find the capture again
    ReferenceTone, // 1 kHz at a fixed low level
    SteppedTone,   // 1 kHz at increasing levels: margin and saturation onset
    Sweep          // logarithmic sweep: frequency response and distortion
};

enum class ChannelMask
{
    Left,
    Right,
    Both
};

struct Segment
{
    SegmentKind kind = SegmentKind::Silence;
    ChannelMask channels = ChannelMask::Both;
    std::int64_t start = 0; // samples from the start of the sequence
    std::int64_t length = 0;
    double levelDbfs = -200.0;
    double startHz = 0.0; // tone frequency, or sweep start
    double endHz = 0.0;   // sweep end
    bool needsConfirmation = false;
    int step = 0;         // index among the stepped levels of its channel
    std::string label;
};

enum class Profile
{
    Full,  // the whole measurement
    Quick  // a short, low-level check
};

struct SequenceOptions
{
    double sampleRate = 48000.0;
    Profile profile = Profile::Full;
    double startLevelDbfs = -40.0;
    double maxLevelDbfs = -6.0;
    double stepDb = 3.0;
    int markerVariant = 0; // 0..7: which chirp; changes the sequence's identity
};

struct CalibrationSequence
{
    std::uint64_t id = 0; // fingerprint of the options; the same options always give the same id
    SequenceOptions options;
    std::vector<Segment> segments;
    std::int64_t totalSamples = 0;
    double peakLevelDbfs = -200.0;
    bool valid() const noexcept { return !segments.empty(); }
};

// The marker as samples (one channel), for correlation: the same chirp the sequence plays.
std::vector<float> markerSamples(const SequenceOptions& options);

// Empty (not valid) when the options are out of range: rate, levels or step.
CalibrationSequence buildSequence(const SequenceOptions& options);

// Renders frames [start, start + count) of the sequence; anything past the end is silence.
void render(const CalibrationSequence& sequence, std::int64_t start, std::int64_t count, float* left, float* right);
} // namespace reeltease::calibration
