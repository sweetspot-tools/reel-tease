// Plays a long side through the fake device and reports whether it stayed trustworthy: no underruns, no read errors,
// no clipping, exact length. Meant for soak runs ("--minutes 45 --speed 30") and as a short CI check.
//
//   reel_tease_audio_smoke [--minutes M] [--rate HZ] [--speed X] [--block N]
//
// The sources are synthesised on the fly (mixed 44.1 / 48 / 96 kHz tones at -20 dBFS), so a 45 minute side needs no files
// and no memory. --speed drives the device that many times faster than real time.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "AudioEngine.h"
#include "FakeAudioDeviceBackend.h"
#include "TrackSource.h"

using namespace reeltease;
using namespace reeltease::audio;

namespace
{
constexpr double kPi = 3.14159265358979323846;

class ToneSource final : public TrackSource
{
public:
    ToneSource(double seconds, double rate, double hz) : frames(static_cast<std::int64_t>(seconds * rate)), rate_(rate), hz_(hz) {}
    TrackSourceInfo info() const override { return {frames, rate_}; }
    std::int64_t read(float* left, float* right, std::int64_t start, std::int64_t count) override
    {
        const auto n = std::max<std::int64_t>(0, std::min(count, frames - start));
        for (std::int64_t i = 0; i < n; ++i)
        {
            const auto v = static_cast<float>(0.1 * std::sin(2.0 * kPi * hz_ * static_cast<double>(start + i) / rate_));
            left[i] = right[i] = v;
        }
        return n;
    }

private:
    std::int64_t frames;
    double rate_, hz_;
};

class ToneFactory final : public TrackSourceFactory
{
public:
    std::unique_ptr<TrackSource> open(const Track& track, std::string&) override
    {
        static const double rates[] = {44100.0, 48000.0, 96000.0};
        const double rate = rates[track.id.value % 3];
        return std::make_unique<ToneSource>(track.duration.seconds(), rate, 220.0 + 110.0 * static_cast<double>(track.id.value % 5));
    }
};

long peakResidentKb()
{
    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line))
        if (line.rfind("VmHWM:", 0) == 0)
            return std::strtol(line.c_str() + 6, nullptr, 10);
    return -1; // not available on this platform
}
} // namespace

int main(int argc, char** argv)
{
    double minutes = 2.0, rate = 48000.0, speed = 30.0;
    int block = 512;
    for (int i = 1; i + 1 < argc; i += 2)
    {
        const std::string key = argv[i];
        const double value = std::atof(argv[i + 1]);
        if (key == "--minutes") minutes = value;
        else if (key == "--rate") rate = value;
        else if (key == "--speed") speed = value;
        else if (key == "--block") block = static_cast<int>(value);
        else
        {
            std::fprintf(stderr, "unknown option %s\n", key.c_str());
            return 2;
        }
    }
    if (!(minutes > 0.0) || !(rate > 0.0) || !(speed > 0.0) || block < 16)
    {
        std::fprintf(stderr, "usage: reel_tease_audio_smoke [--minutes M] [--rate HZ] [--speed X] [--block N]\n");
        return 2;
    }

    // Tracks of 2-4 minutes with 2 s between them, until the side is long enough.
    auto snapshot = std::make_shared<PlaybackSnapshot>();
    snapshot->sideA.preRoll = Duration::fromSeconds(1.0);
    snapshot->sideA.postRoll = Duration::fromSeconds(1.0);
    const double wanted = minutes * 60.0;
    double total = 2.0;
    for (std::uint64_t id = 1; total < wanted; ++id)
    {
        Track t;
        t.id = TrackId{id};
        t.path = "tone-" + std::to_string(id);
        t.duration = Duration::fromSeconds(std::min(120.0 + 40.0 * static_cast<double>(id % 4), wanted - total + 1.0));
        t.transition.pause = Duration::fromSeconds(2.0);
        total += t.duration.seconds() + 2.0;
        snapshot->sideA.tracks.push_back(t);
    }

    FakeAudioDeviceBackend backend(rate, 2);
    AudioEngine engine(backend);
    engine.setSourceFactory(std::make_shared<ToneFactory>());
    if (engine.prepare(snapshot) != EngineResult::Ok || engine.startSide(SideId::A) != EngineResult::Ok)
    {
        std::fprintf(stderr, "could not start the side\n");
        return 2;
    }

    const auto expected = engine.transport().totalSamples;
    const double blockMicros = 1.0e6 * block / rate;
    std::vector<double> durations;
    durations.reserve(static_cast<std::size_t>(expected / block) + 8);
    const auto started = std::chrono::steady_clock::now();
    auto next = started;
    while (engine.transport().state == EngineState::Playing)
    {
        const auto t0 = std::chrono::steady_clock::now();
        backend.driveBlock(block);
        durations.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count());
        next += std::chrono::microseconds(static_cast<long>(blockMicros / speed));
        std::this_thread::sleep_until(next);
    }
    const auto wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();

    const auto t = engine.transport();
    const auto meters = engine.meters();
    engine.stop();

    std::sort(durations.begin(), durations.end());
    const double p99 = durations.empty() ? 0.0 : durations[static_cast<std::size_t>(static_cast<double>(durations.size() - 1) * 0.99)];
    const double worst = durations.empty() ? 0.0 : durations.back();

    std::printf("side: %.1f min, %zu tracks, %lld samples at %.0f Hz\n", total / 60.0, snapshot->sideA.tracks.size(),
                static_cast<long long>(expected), rate);
    std::printf("played %lld samples in %.1f s (%.0fx real time)\n", static_cast<long long>(t.positionSamples), wall,
                (static_cast<double>(expected) / rate) / wall);
    std::printf("underruns %lld, read errors %lld, clipped %lld, trusted %s\n", static_cast<long long>(t.underruns),
                static_cast<long long>(t.readErrors), static_cast<long long>(t.clippedSamples), t.trusted ? "yes" : "NO");
    std::printf("callback time: p99 %.0f us, worst %.0f us, block period %.0f us\n", p99, worst, blockMicros);
    std::printf("meters: sample peak %.2f dBFS, integrated %.1f LUFS\n", meters.samplePeakDb[0], meters.integratedLufs);
    if (const auto kb = peakResidentKb(); kb >= 0)
        std::printf("peak resident memory: %.1f MB\n", static_cast<double>(kb) / 1024.0);

    const bool exact = t.positionSamples == expected && t.state == EngineState::Finished;
    // The callback must not need more than the time it represents. Judged on the 99th percentile: this measures wall
    // time, so on a shared machine a single preempted block says nothing about the code. A missed block that matters
    // shows up as an underrun, which fails the run on its own.
    const bool fast = p99 < blockMicros;
    if (!exact)
        std::printf("FAIL: length mismatch or did not finish\n");
    if (!t.trusted)
        std::printf("FAIL: the playback is not trustworthy\n");
    if (!fast)
        std::printf("FAIL: more than 1%% of the callbacks took longer than their block\n");
    return exact && t.trusted && fast ? 0 : 1;
}
