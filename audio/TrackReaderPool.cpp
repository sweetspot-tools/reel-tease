#include "TrackReaderPool.h"

#include <algorithm>
#include <cmath>

namespace reeltease::audio
{
namespace
{
constexpr std::int64_t kChunk = 2048;

float cubic(float y0, float y1, float y2, float y3, float t) noexcept
{
    // Catmull-Rom through y1..y2.
    return 0.5f * ((2.0f * y1) + (-y0 + y2) * t + (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3) * t * t
                   + (-y0 + 3.0f * y1 - 3.0f * y2 + y3) * t * t * t);
}
} // namespace

TrackReaderPool::TrackReaderPool(const SideTimeline& t, std::vector<std::unique_ptr<TrackSource>> s, ReaderMode mode)
    : timeline(t),
      sources(std::move(s)),
      capacity(std::max<std::int64_t>(4096, static_cast<std::int64_t>(std::llround(t.deviceRate() * 2.0)))),
      ringL(static_cast<std::size_t>(capacity), 0.0f),
      ringR(static_cast<std::size_t>(capacity), 0.0f)
{
    for (const auto& seg : timeline.segments())
        if (seg.kind == SegmentKind::Track)
            trackSegments.push_back(seg);

    if (mode == ReaderMode::Threaded)
        worker = std::thread([this] { loop(); });
}

TrackReaderPool::~TrackReaderPool()
{
    quit = true;
    if (worker.joinable())
        worker.join();
}

void TrackReaderPool::loop()
{
    while (!quit.load(std::memory_order_relaxed))
    {
        fill();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

bool TrackReaderPool::primed() const noexcept
{
    const auto total = timeline.streamSamples();
    return written.load(std::memory_order_acquire) >= std::min(total, capacity / 2);
}

bool TrackReaderPool::waitUntilPrimed(std::chrono::milliseconds timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!primed())
    {
        if (std::chrono::steady_clock::now() >= deadline)
            return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

void TrackReaderPool::fill()
{
    const auto total = timeline.streamSamples();
    for (;;)
    {
        const auto c = consumed.load(std::memory_order_acquire);
        auto w = written.load(std::memory_order_relaxed);
        if (w < c) // the player has moved past what we had: skip, that audio is gone
        {
            w = c;
            written.store(w, std::memory_order_release);
        }
        if (w >= total || w >= c + capacity)
            return;

        // Never cross into the next track in one go: each track has its own source and rate.
        const auto it = std::upper_bound(trackSegments.begin(), trackSegments.end(), w,
                                         [](std::int64_t v, const Segment& s) { return v < s.streamStart; });
        const auto& seg = *(it - 1);
        const auto inTrack = seg.streamStart + seg.length - w;
        const auto m = std::min({kChunk, c + capacity - w, total - w, inTrack});

        renderChunk(w, m);
        written.store(w + m, std::memory_order_release);
    }
}

void TrackReaderPool::renderChunk(std::int64_t streamIndex, std::int64_t frames)
{
    const auto it = std::upper_bound(trackSegments.begin(), trackSegments.end(), streamIndex,
                                     [](std::int64_t v, const Segment& s) { return v < s.streamStart; });
    const auto& seg = *(it - 1);
    auto& source = *sources[static_cast<std::size_t>(seg.trackIndex)];
    const auto info = source.info();
    const auto offset = streamIndex - seg.streamStart;

    outL.assign(static_cast<std::size_t>(frames), 0.0f);
    outR.assign(static_cast<std::size_t>(frames), 0.0f);

    if (sameRate(info.sampleRate, timeline.deviceRate()))
    {
        const auto got = source.read(outL.data(), outR.data(), seg.sourceStart + offset, frames);
        if (got < frames)
            errors.fetch_add(1, std::memory_order_relaxed);
    }
    else
    {
        const double ratio = info.sampleRate / timeline.deviceRate();
        const auto base = seg.sourceStart;
        const auto first = std::max<std::int64_t>(0, base + static_cast<std::int64_t>(std::floor(static_cast<double>(offset) * ratio)) - 1);
        const auto last = std::min<std::int64_t>(
            info.frames - 1, base + static_cast<std::int64_t>(std::floor(static_cast<double>(offset + frames - 1) * ratio)) + 2);
        const auto count = std::max<std::int64_t>(1, last - first + 1);
        scratchL.assign(static_cast<std::size_t>(count), 0.0f);
        scratchR.assign(static_cast<std::size_t>(count), 0.0f);
        const auto got = source.read(scratchL.data(), scratchR.data(), first, count);
        if (got < count)
            errors.fetch_add(1, std::memory_order_relaxed);

        const auto at = [&](const std::vector<float>& v, std::int64_t i) {
            return v[static_cast<std::size_t>(std::clamp<std::int64_t>(i, first, last) - first)];
        };
        for (std::int64_t j = 0; j < frames; ++j)
        {
            const double p = static_cast<double>(base) + static_cast<double>(offset + j) * ratio;
            const auto i = static_cast<std::int64_t>(std::floor(p));
            const auto t = static_cast<float>(p - static_cast<double>(i));
            outL[static_cast<std::size_t>(j)] = cubic(at(scratchL, i - 1), at(scratchL, i), at(scratchL, i + 1), at(scratchL, i + 2), t);
            outR[static_cast<std::size_t>(j)] = cubic(at(scratchR, i - 1), at(scratchR, i), at(scratchR, i + 1), at(scratchR, i + 2), t);
        }
    }

    for (std::int64_t j = 0; j < frames; ++j)
    {
        const auto slot = static_cast<std::size_t>((streamIndex + j) % capacity);
        ringL[slot] = outL[static_cast<std::size_t>(j)];
        ringR[slot] = outR[static_cast<std::size_t>(j)];
    }
}

std::int64_t TrackReaderPool::pull(std::int64_t streamIndex, std::int64_t count, float* left, float* right) noexcept
{
    const auto w = written.load(std::memory_order_acquire);
    const auto available = std::clamp<std::int64_t>(w - streamIndex, 0, std::min(count, capacity));
    for (std::int64_t j = 0; j < available; ++j)
    {
        const auto slot = static_cast<std::size_t>((streamIndex + j) % capacity);
        left[j] = ringL[slot];
        right[j] = ringR[slot];
    }
    for (std::int64_t j = available; j < count; ++j)
    {
        left[j] = 0.0f;
        right[j] = 0.0f;
    }
    consumed.store(streamIndex + count, std::memory_order_release);
    return count - available;
}
} // namespace reeltease::audio
