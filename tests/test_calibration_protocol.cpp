#include <cmath>
#include <random>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "CalibrationProtocol.h"
#include "InterfaceLoopback.h"
#include "SafetyCheck.h"
#include "SignalAligner.h"

using namespace reeltease::calibration;
using Catch::Approx;

namespace
{
CalibrationSequence full(double rate = 48000.0, int variant = 0)
{
    SequenceOptions o;
    o.sampleRate = rate;
    o.markerVariant = variant;
    return buildSequence(o);
}

struct Stereo
{
    std::vector<float> l, r;
};

Stereo renderAll(const CalibrationSequence& s)
{
    Stereo out{std::vector<float>(static_cast<std::size_t>(s.totalSamples)), std::vector<float>(static_cast<std::size_t>(s.totalSamples))};
    render(s, 0, s.totalSamples, out.l.data(), out.r.data());
    return out;
}

// A cable between the output and the input: a delay, a gain per channel, optional swap, inversion, noise, and dropout.
struct Cable
{
    std::int64_t delay = 0;
    double leftGainDb = 0.0, rightGainDb = 0.0;
    bool swap = false, invertLeft = false, invertRight = false, cutLeft = false, cutRight = false;
    double noiseDbfs = -200.0;
    std::int64_t lead = 0; // extra silence captured before the sequence
};

Stereo through(const Stereo& in, const Cable& c)
{
    const auto n = in.l.size() + static_cast<std::size_t>(c.delay + c.lead) + 24000;
    Stereo out{std::vector<float>(n, 0.0f), std::vector<float>(n, 0.0f)};
    std::mt19937 rng(7);
    std::normal_distribution<double> noise(0.0, std::pow(10.0, c.noiseDbfs / 20.0));
    for (std::size_t i = 0; i < in.l.size(); ++i)
    {
        const auto k = i + static_cast<std::size_t>(c.delay + c.lead);
        const double gl = std::pow(10.0, c.leftGainDb / 20.0) * (c.invertLeft ? -1.0 : 1.0) * (c.cutLeft ? 0.0 : 1.0);
        const double gr = std::pow(10.0, c.rightGainDb / 20.0) * (c.invertRight ? -1.0 : 1.0) * (c.cutRight ? 0.0 : 1.0);
        const double a = in.l[i] * gl, b = in.r[i] * gr;
        (c.swap ? out.r : out.l)[k] = static_cast<float>(a);
        (c.swap ? out.l : out.r)[k] = static_cast<float>(b);
    }
    if (c.noiseDbfs > -150.0)
        for (std::size_t i = 0; i < n; ++i)
        {
            out.l[i] += static_cast<float>(noise(rng));
            out.r[i] += static_cast<float>(noise(rng));
        }
    return out;
}

double rms(const std::vector<float>& v, std::int64_t from, std::int64_t n)
{
    double e = 0.0;
    for (std::int64_t i = from; i < from + n; ++i)
        e += static_cast<double>(v[static_cast<std::size_t>(i)]) * v[static_cast<std::size_t>(i)];
    return std::sqrt(e / static_cast<double>(n));
}

RoutingPlan goodRouting()
{
    RoutingPlan p;
    p.outputDevice = "Interface";
    p.inputDevice = "Interface";
    p.outputChannels = {0, 1};
    p.inputChannels = {0, 1};
    return p;
}
} // namespace

// ---- the sequence ----------------------------------------------------------------------------------------------------

TEST_CASE("a sequence has a stable identity: same options, same id and samples; any change, a different id", "[calibration][sequence]")
{
    const auto a = full(), b = full();
    CHECK(a.id == b.id);
    CHECK(a.totalSamples == b.totalSamples);
    const auto x = renderAll(a), y = renderAll(b);
    CHECK(x.l == y.l);
    CHECK(x.r == y.r);
    CHECK(full(44100.0).id != a.id);
    CHECK(full(48000.0, 3).id != a.id);
    SequenceOptions quick;
    quick.profile = Profile::Quick;
    CHECK(buildSequence(quick).id != a.id);
}

TEST_CASE("options out of range give no sequence", "[calibration][sequence]")
{
    SequenceOptions o;
    o.sampleRate = 100.0;
    CHECK_FALSE(buildSequence(o).valid());
    o = {};
    o.startLevelDbfs = -5.0; // too loud to start with
    CHECK_FALSE(buildSequence(o).valid());
    o = {};
    o.maxLevelDbfs = 0.0; // would reach full scale
    CHECK_FALSE(buildSequence(o).valid());
    o = {};
    o.stepDb = 0.1;
    CHECK_FALSE(buildSequence(o).valid());
    o = {};
    o.markerVariant = 9;
    CHECK_FALSE(buildSequence(o).valid());
}

TEST_CASE("the sequence starts quiet and silent before anything", "[calibration][sequence]")
{
    const auto s = full();
    REQUIRE(s.segments.front().kind == SegmentKind::Silence);
    CHECK(s.segments.front().length >= 24000); // a noise-floor stretch first
    // every level in the first half of the tones is under the confirmation ceiling
    for (const auto& seg : s.segments)
        if (seg.kind == SegmentKind::ReferenceTone || seg.kind == SegmentKind::Marker)
        {
            CHECK(seg.levelDbfs <= kLowLevelCeilingDbfs);
            CHECK_FALSE(seg.needsConfirmation);
        }
    CHECK(s.peakLevelDbfs <= -6.0 + 1.0e-9);
    // segments are contiguous
    std::int64_t at = 0;
    for (const auto& seg : s.segments)
    {
        CHECK(seg.start == at);
        at += seg.length;
    }
    CHECK(at == s.totalSamples);
}

TEST_CASE("stronger tones are flagged, in steps, never above the maximum", "[calibration][sequence]")
{
    const auto s = full();
    int flagged = 0;
    double previous = -200.0;
    for (const auto& seg : s.segments)
    {
        if (seg.kind == SegmentKind::SteppedTone && seg.channels == ChannelMask::Left)
        {
            CHECK(seg.levelDbfs > previous);
            previous = seg.levelDbfs;
            CHECK(seg.needsConfirmation == (seg.levelDbfs > kLowLevelCeilingDbfs));
        }
        flagged += seg.needsConfirmation ? 1 : 0;
    }
    CHECK(flagged > 0);
    CHECK(previous <= -6.0 + 1.0e-9);
    CHECK(previous > -9.0); // the last step is within one step of the maximum
}

TEST_CASE("tone levels are exact", "[calibration][sequence]")
{
    const auto s = full();
    const auto audio = renderAll(s);
    for (const auto& seg : s.segments)
    {
        if (seg.kind != SegmentKind::ReferenceTone && seg.kind != SegmentKind::SteppedTone)
            continue;
        const auto mid = seg.start + seg.length / 4;
        const double measured = 20.0 * std::log10(rms(seg.channels == ChannelMask::Left ? audio.l : audio.r, mid, seg.length / 2));
        INFO(seg.label << " step " << seg.step);
        CHECK(measured == Approx(seg.levelDbfs - 3.0103).margin(0.05)); // RMS of a sine is 3.01 dB under its peak
    }
}

TEST_CASE("tones ramp in and out: no click at the edges", "[calibration][sequence]")
{
    const auto s = full();
    const auto audio = renderAll(s);
    for (const auto& seg : s.segments)
    {
        if (seg.kind == SegmentKind::Silence)
            continue;
        const auto& ch = seg.channels == ChannelMask::Right ? audio.r : audio.l;
        const double amp = std::pow(10.0, seg.levelDbfs / 20.0);
        CHECK(std::abs(ch[static_cast<std::size_t>(seg.start)]) < 0.02 * amp);
        CHECK(std::abs(ch[static_cast<std::size_t>(seg.start + seg.length - 1)]) < 0.02 * amp);
        // the steepest step in the first 10 ms stays a small fraction of the amplitude
        double biggest = 0.0;
        for (std::int64_t i = seg.start + 1; i < seg.start + 480; ++i)
            biggest = std::max(biggest, std::abs(static_cast<double>(ch[static_cast<std::size_t>(i)]) - ch[static_cast<std::size_t>(i - 1)]));
        CHECK(biggest < 0.2 * amp);
    }
}

TEST_CASE("a tone for one channel leaves the other exactly silent", "[calibration][sequence]")
{
    const auto s = full();
    const auto audio = renderAll(s);
    for (const auto& seg : s.segments)
    {
        if (seg.kind == SegmentKind::Silence || seg.channels == ChannelMask::Both)
            continue;
        const auto& other = seg.channels == ChannelMask::Left ? audio.r : audio.l;
        for (std::int64_t i = seg.start; i < seg.start + seg.length; ++i)
            REQUIRE(other[static_cast<std::size_t>(i)] == 0.0f);
    }
    for (const auto& seg : s.segments)
        if (seg.kind == SegmentKind::Silence)
            for (std::int64_t i = seg.start; i < seg.start + seg.length; ++i)
                REQUIRE(audio.l[static_cast<std::size_t>(i)] == 0.0f);
}

TEST_CASE("rendering in pieces equals rendering at once", "[calibration][sequence]")
{
    const auto s = full();
    const auto whole = renderAll(s);
    std::vector<float> l(4096), r(4096);
    for (std::int64_t at = 0; at < 200000; at += 4096)
    {
        render(s, at, 4096, l.data(), r.data());
        for (int i = 0; i < 4096 && at + i < s.totalSamples; ++i)
            REQUIRE(l[static_cast<std::size_t>(i)] == whole.l[static_cast<std::size_t>(at + i)]);
    }
}

TEST_CASE("the quick profile is short and stays in the low-level range", "[calibration][sequence]")
{
    SequenceOptions o;
    o.profile = Profile::Quick;
    const auto q = buildSequence(o);
    REQUIRE(q.valid());
    CHECK(q.totalSamples < full().totalSamples / 4);
    for (const auto& seg : q.segments)
        CHECK_FALSE(seg.needsConfirmation);
}

// ---- alignment ------------------------------------------------------------------------------------------------------

TEST_CASE("the aligner finds the marker at any delay, with the right polarity", "[calibration][align]")
{
    const auto marker = markerSamples(SequenceOptions{});
    for (std::int64_t delay : {0, 1, 777, 12345, 70000})
    {
        std::vector<float> cap(static_cast<std::size_t>(delay) + marker.size() + 5000, 0.0f);
        for (std::size_t i = 0; i < marker.size(); ++i)
            cap[static_cast<std::size_t>(delay) + i] = marker[i] * 0.3f;
        const auto a = alignSignal(marker, cap);
        REQUIRE(a.found);
        CHECK(a.offset == delay);
        CHECK(a.confidence > 0.95);
        CHECK_FALSE(a.inverted);
    }
    std::vector<float> flipped(marker.size() + 1000, 0.0f);
    for (std::size_t i = 0; i < marker.size(); ++i)
        flipped[500 + i] = -marker[i];
    const auto f = alignSignal(marker, flipped);
    CHECK(f.found);
    CHECK(f.inverted);
}

TEST_CASE("noise alone is not aligned to anything", "[calibration][align]")
{
    const auto marker = markerSamples(SequenceOptions{});
    std::mt19937 rng(3);
    std::normal_distribution<float> n(0.0f, 0.1f);
    std::vector<float> cap(200000);
    for (auto& v : cap)
        v = n(rng);
    CHECK_FALSE(alignSignal(marker, cap).found);
    CHECK_FALSE(alignSignal(marker, std::vector<float>(10)).found); // shorter than the reference
}

TEST_CASE("another sequence's marker is not mistaken for this one", "[calibration][align]")
{
    SequenceOptions a, b;
    b.markerVariant = 5;
    const auto ma = markerSamples(a), mb = markerSamples(b);
    std::vector<float> cap(ma.size() + 20000, 0.0f);
    for (std::size_t i = 0; i < mb.size(); ++i)
        cap[3000 + i] = mb[i];
    const auto r = alignSignal(ma, cap);
    CHECK((!r.found || r.confidence < 0.6));
}

// ---- safety ---------------------------------------------------------------------------------------------------------

TEST_CASE("routing checks block an unsafe or incomplete setup", "[calibration][safety]")
{
    CHECK_FALSE(blocked(checkRouting(goodRouting())));

    auto p = goodRouting();
    p.inputMonitoringEnabled = true;
    CHECK(blocked(checkRouting(p)));
    CHECK(checkRouting(p).front().message.find("monitoring") != std::string::npos);

    p = goodRouting();
    p.outputDevice.clear();
    CHECK(blocked(checkRouting(p)));
    p = goodRouting();
    p.outputChannels = {1, 1};
    CHECK(blocked(checkRouting(p)));
    p = goodRouting();
    p.inputChannels = {0};
    CHECK(blocked(checkRouting(p)));
    p = goodRouting();
    p.inputChannels = {0, -1};
    CHECK(blocked(checkRouting(p)));
}

TEST_CASE("the quiet probe tells a good loop from none, a hot one and a feedback loop", "[calibration][safety]")
{
    const auto probe = markerSamples(SequenceOptions{});
    const auto place = [&](double gainDb, std::int64_t delay, double echo, std::size_t extra) {
        std::vector<float> cap(probe.size() * 4 + extra, 0.0f);
        const double g = std::pow(10.0, gainDb / 20.0);
        for (std::size_t i = 0; i < probe.size(); ++i)
        {
            cap[static_cast<std::size_t>(delay) + i] += static_cast<float>(probe[i] * g);
            const auto again = static_cast<std::size_t>(delay) * 2 + i;
            if (echo > 0.0 && again < cap.size())
                cap[again] += static_cast<float>(probe[i] * g * echo);
        }
        return cap;
    };
    CHECK(analyseProbe(probe, place(-12.0, 4800, 0.0, 0)).verdict == LoopVerdict::Safe);
    CHECK(analyseProbe(probe, place(-12.0, 4800, 0.0, 0)).gainDb == Approx(-12.0).margin(0.2));
    CHECK(analyseProbe(probe, std::vector<float>(probe.size() * 3, 0.0f)).verdict == LoopVerdict::NoReturn);
    CHECK(analyseProbe(probe, place(+12.0, 4800, 0.0, 0)).verdict == LoopVerdict::GainTooHigh);
    // the same probe again at twice the delay: the signature of a loop
    const auto loop = analyseProbe(probe, place(-6.0, 30000, 0.8, 0));
    CHECK(loop.verdict == LoopVerdict::Regenerative);
    CHECK(loop.echoRatio > 0.5);
    CHECK_FALSE(loop.message.empty());
}

// ---- loopback -------------------------------------------------------------------------------------------------------

TEST_CASE("loopback: delay, gain and balance are recovered", "[calibration][loopback]")
{
    const auto s = full();
    Cable c;
    c.delay = 2345;
    c.leftGainDb = -3.0;
    c.rightGainDb = -4.5;
    c.lead = 9000;
    const auto cap = through(renderAll(s), c);
    const auto r = characterizeLoopback(s, cap.l, cap.r);
    REQUIRE(r.quality == Quality::Ok);
    CHECK(r.latencySamples == 2345 + 9000);
    CHECK(r.left.gainDb == Approx(-3.0).margin(0.1));
    CHECK(r.right.gainDb == Approx(-4.5).margin(0.1));
    CHECK(r.imbalanceDb == Approx(-1.5).margin(0.1));
    CHECK_FALSE(r.swapped);
    CHECK_FALSE(r.left.inverted);
    CHECK_FALSE(r.right.inverted);
    CHECK(r.left.present);
    CHECK(r.right.present);
}

TEST_CASE("loopback: a channel swap is detected and reported, not measured as a wrong gain", "[calibration][loopback]")
{
    const auto s = full();
    Cable c;
    c.swap = true;
    c.leftGainDb = -2.0;
    c.rightGainDb = -5.0;
    const auto cap = through(renderAll(s), c);
    const auto r = characterizeLoopback(s, cap.l, cap.r);
    REQUIRE(r.quality == Quality::Ok);
    CHECK(r.swapped);
    CHECK(r.left.gainDb == Approx(-2.0).margin(0.1)); // each channel's own gain, from the input that carried it
    CHECK(r.right.gainDb == Approx(-5.0).margin(0.1));
    CHECK(r.message.find("swapped") != std::string::npos);
}

TEST_CASE("loopback: polarity inversion is detected per channel", "[calibration][loopback]")
{
    const auto s = full();
    Cable c;
    c.invertRight = true;
    const auto cap = through(renderAll(s), c);
    const auto r = characterizeLoopback(s, cap.l, cap.r);
    REQUIRE(r.quality == Quality::Ok);
    CHECK_FALSE(r.left.inverted);
    CHECK(r.right.inverted);
}

TEST_CASE("loopback: a missing channel is inconclusive and says which", "[calibration][loopback]")
{
    const auto s = full();
    Cable c;
    c.cutRight = true;
    const auto cap = through(renderAll(s), c);
    const auto r = characterizeLoopback(s, cap.l, cap.r);
    CHECK(r.quality == Quality::Inconclusive);
    CHECK(r.message.find("right") != std::string::npos);
}

TEST_CASE("loopback: no sequence in the capture, or a capture with nothing, is reported as such", "[calibration][loopback]")
{
    const auto s = full();
    std::mt19937 rng(9);
    std::normal_distribution<float> n(0.0f, 0.01f);
    std::vector<float> a(400000), b(400000);
    for (auto& v : a) v = n(rng);
    for (auto& v : b) v = n(rng);
    CHECK(characterizeLoopback(s, a, b).quality == Quality::NoSignal);
    CHECK(characterizeLoopback(s, {}, {}).quality == Quality::NoSignal);
    CHECK(characterizeLoopback(CalibrationSequence{}, a, b).quality == Quality::NoSignal);
}

TEST_CASE("loopback: noise on the input is measured, and a tone still found under it", "[calibration][loopback]")
{
    const auto s = full();
    Cable c;
    c.noiseDbfs = -60.0;
    c.lead = 30000;
    const auto cap = through(renderAll(s), c);
    const auto r = characterizeLoopback(s, cap.l, cap.r);
    REQUIRE(r.quality == Quality::Ok);
    CHECK(r.left.noiseDbfs == Approx(-60.0).margin(1.5));
    CHECK(r.left.gainDb == Approx(0.0).margin(0.2));
}

// ---- protocol -------------------------------------------------------------------------------------------------------

TEST_CASE("nothing is emitted until the routing passed and the user confirmed", "[calibration][protocol]")
{
    CalibrationProtocol idle;
    std::vector<float> l(4800, 9.0f), r(4800, 9.0f);
    idle.renderNext(4800, l.data(), r.data());
    for (float v : l) REQUIRE(v == 0.0f);

    CalibrationProtocol blockedOne;
    auto bad = goodRouting();
    bad.inputMonitoringEnabled = true;
    CHECK(blockedOne.load(full(), bad) == ProtocolState::Blocked);
    CHECK_FALSE(blockedOne.confirmStart()); // a blocked setup cannot be confirmed
    blockedOne.renderNext(4800, l.data(), r.data());
    CHECK(blockedOne.position() == 0);

    CalibrationProtocol ready;
    REQUIRE(ready.load(full(), goodRouting()) == ProtocolState::Ready);
    std::fill(l.begin(), l.end(), 9.0f);
    ready.renderNext(4800, l.data(), r.data()); // not confirmed yet
    for (float v : l) REQUIRE(v == 0.0f);
    CHECK(ready.position() == 0);
    CHECK(ready.emittedPeakDbfs() < -150.0);
}

TEST_CASE("it runs through the quiet part, then waits for confirmation before stronger tones", "[calibration][protocol]")
{
    CalibrationProtocol p;
    REQUIRE(p.load(full(), goodRouting()) == ProtocolState::Ready);
    REQUIRE(p.confirmStart());
    std::vector<float> l(4800), r(4800);
    int guard = 0;
    while (p.state() == ProtocolState::Running && guard++ < 10000)
        p.renderNext(4800, l.data(), r.data());
    REQUIRE(p.state() == ProtocolState::AwaitingConfirmation);
    CHECK(p.emittedPeakDbfs() <= kLowLevelCeilingDbfs + 1.0e-9); // nothing stronger so far
    const auto stoppedAt = p.position();

    // silent while waiting, and the position does not move
    std::fill(l.begin(), l.end(), 9.0f);
    p.renderNext(4800, l.data(), r.data());
    for (float v : l) REQUIRE(v == 0.0f);
    CHECK(p.position() == stoppedAt);

    REQUIRE(p.confirmStrongerTones());
    guard = 0;
    while (p.state() == ProtocolState::Running && guard++ < 100000)
        p.renderNext(4800, l.data(), r.data());
    CHECK(p.state() == ProtocolState::Completed);
    CHECK(p.emittedPeakDbfs() <= -6.0 + 0.01);
    CHECK(p.position() == p.total());
    CHECK(p.progress() == Approx(1.0));
}

TEST_CASE("the gate holds inside a block: not a sample of the strong tone leaks out", "[calibration][protocol]")
{
    CalibrationProtocol p;
    REQUIRE(p.load(full(), goodRouting()) == ProtocolState::Ready);
    p.confirmStart();
    std::vector<float> l(1 << 20), r(1 << 20);
    p.renderNext(static_cast<std::int64_t>(l.size()), l.data(), r.data()); // one huge block
    CHECK(p.state() == ProtocolState::AwaitingConfirmation);
    double peak = 0.0;
    for (float v : l) peak = std::max(peak, std::abs(static_cast<double>(v)));
    CHECK(20.0 * std::log10(peak) <= kLowLevelCeilingDbfs + 1.0e-9);
}

TEST_CASE("confirmations only work in their own state", "[calibration][protocol]")
{
    CalibrationProtocol p;
    CHECK_FALSE(p.confirmStart());
    CHECK_FALSE(p.confirmStrongerTones());
    p.load(full(), goodRouting());
    CHECK_FALSE(p.confirmStrongerTones()); // not waiting for it
    REQUIRE(p.confirmStart());
    CHECK_FALSE(p.confirmStart());
}

TEST_CASE("cancel stops at once and stays stopped; reset allows a new run", "[calibration][protocol]")
{
    CalibrationProtocol p;
    p.load(full(), goodRouting());
    p.confirmStart();
    std::vector<float> l(4800), r(4800);
    p.renderNext(4800, l.data(), r.data());
    p.cancel();
    CHECK(p.state() == ProtocolState::Cancelled);
    const auto at = p.position();
    std::fill(l.begin(), l.end(), 9.0f);
    p.renderNext(4800, l.data(), r.data());
    for (float v : l) REQUIRE(v == 0.0f);
    CHECK(p.position() == at);
    CHECK_FALSE(p.confirmStart());

    p.load(full(), goodRouting()); // a new run re-checks the routing
    CHECK(p.state() == ProtocolState::Ready);
    CHECK(p.position() == 0);
}

TEST_CASE("a lost device fails the run and says why", "[calibration][protocol]")
{
    CalibrationProtocol p;
    p.load(full(), goodRouting());
    p.confirmStart();
    p.deviceLost();
    CHECK(p.state() == ProtocolState::Failed);
    CHECK(p.failureReason().find("device") != std::string::npos);
}

TEST_CASE("an unsafe probe ends the run before stronger tones", "[calibration][protocol]")
{
    CalibrationProtocol p;
    p.load(full(), goodRouting());
    p.confirmStart();
    ProbeAnalysis loop;
    loop.verdict = LoopVerdict::Regenerative;
    loop.message = describe(LoopVerdict::Regenerative);
    p.probeResult(loop);
    CHECK(p.state() == ProtocolState::Failed);
    CHECK(p.failureReason().find("feedback") != std::string::npos);
    std::vector<float> l(480, 9.0f), r(480, 9.0f);
    p.renderNext(480, l.data(), r.data());
    for (float v : l) REQUIRE(v == 0.0f);

    CalibrationProtocol q;
    q.load(full(), goodRouting());
    q.confirmStart();
    ProbeAnalysis fine;
    fine.verdict = LoopVerdict::Safe;
    q.probeResult(fine);
    CHECK(q.state() == ProtocolState::Running);
}

TEST_CASE("the current segment is known, for the instructions on screen", "[calibration][protocol]")
{
    CalibrationProtocol p;
    p.load(full(), goodRouting());
    REQUIRE(p.currentSegment() != nullptr);
    CHECK(p.currentSegment()->kind == SegmentKind::Silence);
    CHECK(p.currentSegment()->label == "noise floor");
}
