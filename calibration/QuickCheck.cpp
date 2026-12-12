#include "QuickCheck.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace reeltease::calibration
{
namespace
{
std::string num(double v, int digits = 1)
{
    std::ostringstream s;
    s.setf(std::ios::fixed);
    s.precision(digits);
    s << (v >= 0.0 && digits > 0 ? "" : "") << v;
    return s.str();
}
std::string signedNum(double v) { return (v >= 0.0 ? "+" : "") + num(v); }

CheckItem item(const char* id, const char* label, CheckStatus s, std::string evidence, std::string action = {})
{
    return {id, label, s, std::move(evidence), std::move(action)};
}

void finish(QuickCheckResult& r)
{
    bool mismatch = false, inconclusive = false;
    int bad = 0;
    for (const auto& i : r.items)
    {
        mismatch = mismatch || i.status == CheckStatus::Mismatch;
        inconclusive = inconclusive || i.status == CheckStatus::Inconclusive;
        bad += i.status != CheckStatus::Pass ? 1 : 0;
    }
    r.overall = mismatch ? CheckStatus::Mismatch : inconclusive ? CheckStatus::Inconclusive : CheckStatus::Pass;
    r.summary = r.overall == CheckStatus::Pass ? "The chain matches the calibration."
              : r.overall == CheckStatus::Mismatch ? "The chain is not as it was calibrated: " + std::to_string(bad) + (bad == 1 ? " thing differs." : " things differ.")
                                                    : "The check could not be completed: nothing is confirmed.";
}
} // namespace

const char* toString(CheckStatus s) noexcept
{
    switch (s)
    {
        case CheckStatus::Pass: return "PASS";
        case CheckStatus::Mismatch: return "MISMATCH";
        case CheckStatus::Inconclusive: return "INCONCLUSIVE";
    }
    return "";
}

QuickCheckResult quickCheck(const QuickCheckInput& in)
{
    QuickCheckResult r;
    if (in.reference == nullptr || in.sequence == nullptr || in.left == nullptr || in.right == nullptr)
    {
        r.items.push_back(item("calibration", "Calibration", CheckStatus::Inconclusive, "There is no calibration to check against.", "Run a full calibration."));
        finish(r);
        return r;
    }
    const auto& ref = *in.reference;

    // 1. the calibration itself: valid, and for the equipment in use, and not too old
    if (ref.status != MeasurementStatus::Valid)
        r.items.push_back(item("calibration", "Calibration", CheckStatus::Inconclusive, "The calibration on record is not a valid measurement.", "Run a full calibration."));
    else if (isStale(ref, in.current, in.today))
        r.items.push_back(item("calibration", "Calibration", CheckStatus::Mismatch, "Made on " + ref.date + " for other equipment, or more than a year ago.", "Run a full calibration."));
    else
        r.items.push_back(item("calibration", "Calibration", CheckStatus::Pass, "Made on " + ref.date + " for this equipment."));

    // 2. routing: the same device and channels as the calibration
    if (!ref.device.empty())
    {
        const bool same = ref.device == in.routing.outputDevice && ref.outputChannels == in.routing.outputChannels && ref.inputChannels == in.routing.inputChannels;
        r.items.push_back(same ? item("routing", "Routing", CheckStatus::Pass, "Same device and channels as the calibration.")
                               : item("routing", "Routing", CheckStatus::Mismatch, "The device or the channels are not the ones used for the calibration.",
                                      "Select the calibration's device and channels in Audio, or calibrate again."));
    }
    if (blocked(checkRouting(in.routing)))
        r.items.push_back(item("routing", "Input monitoring", CheckStatus::Mismatch, checkRouting(in.routing).front().message, "Fix the routing, then check again."));

    // 3. the capture: for a two-head deck, find and straighten the playback first
    std::vector<float> left = *in.left, right = *in.right;
    if (ref.flow == DeckFlow::TwoHead)
    {
        const auto rec = recognise(in.sequence->options, left, right);
        if (!rec.recognised || rec.markerVariant != in.sequence->options.markerVariant)
        {
            r.items.push_back(item("signal", "Test signal", CheckStatus::Inconclusive, rec.recognised ? "This is not the quick-check recording." : rec.message,
                                   "Record the quick-check sequence and play it back."));
            finish(r);
            return r;
        }
        if (!rec.complete)
        {
            r.items.push_back(item("signal", "Test signal", CheckStatus::Inconclusive, rec.message, "Play the whole recording back."));
            finish(r);
            return r;
        }
        if (std::abs(rec.speedRatio - 1.0) * 100.0 > kMaxSpeedErrorPercent)
        {
            r.items.push_back(item("signal", "Tape speed", CheckStatus::Inconclusive, "The tape speed differs by " + num(std::abs(rec.speedRatio - 1.0) * 100.0) + "%.",
                                   "Check the deck's speed and the tape, then check again."));
            finish(r);
            return r;
        }
        left = correctSpeed(left, rec.start, rec.speedRatio);
        right = correctSpeed(right, rec.start, rec.speedRatio);
    }
    const auto lb = characterizeLoopback(*in.sequence, left, right);
    if (lb.quality == Quality::NoSignal || (lb.quality == Quality::Inconclusive && lb.left.present && lb.right.present))
    {
        r.items.push_back(item("signal", "Test signal", CheckStatus::Inconclusive, lb.message, "Check the cables and the input levels, then check again."));
        finish(r);
        return r;
    }
    if (lb.quality == Quality::Inconclusive) // a channel is missing: the user can act on that
    {
        r.items.push_back(item("channels", "Channels", CheckStatus::Mismatch, lb.message, "Check the cable of the silent channel and the deck's connections."));
        finish(r);
        return r;
    }
    r.items.push_back(item("signal", "Test signal", CheckStatus::Pass, "Found and aligned."));

    // 4. left and right
    if (lb.swapped != ref.swapped)
        r.items.push_back(item("channels", "Channels", CheckStatus::Mismatch, lb.swapped ? "Left and right are swapped." : "Left and right are no longer swapped as in the calibration.",
                               "Check which cable goes to which channel."));
    else
        r.items.push_back(item("channels", "Channels", CheckStatus::Pass, "Left and right are where they were."));
    if (lb.left.inverted != ref.left.inverted || lb.right.inverted != ref.right.inverted)
        r.items.push_back(item("polarity", "Polarity", CheckStatus::Mismatch, "A channel's polarity differs from the calibration.", "Check the cables and any phase switch."));
    else
        r.items.push_back(item("polarity", "Polarity", CheckStatus::Pass, "Same polarity."));

    // 5. level, per channel
    const double dl = lb.left.gainDb - ref.left.gainDb, dr = lb.right.gainDb - ref.right.gainDb;
    const bool levelBad = std::abs(dl) > kLevelToleranceDb || std::abs(dr) > kLevelToleranceDb;
    const std::string levels = "Left " + signedNum(dl) + " dB, right " + signedNum(dr) + " dB against the calibration.";
    r.items.push_back(levelBad ? item("level", "Level", CheckStatus::Mismatch, levels, "A gain or record level changed: set it back, or calibrate again.")
                               : item("level", "Level", CheckStatus::Pass, levels));

    // 6. noise
    const double nl = lb.left.noiseDbfs - ref.left.noiseDbfs, nr = lb.right.noiseDbfs - ref.right.noiseDbfs;
    const bool noisy = nl > kNoiseToleranceDb || nr > kNoiseToleranceDb;
    const std::string noise = "Noise floor left " + signedNum(nl) + " dB, right " + signedNum(nr) + " dB against the calibration.";
    r.items.push_back(noisy ? item("noise", "Noise", CheckStatus::Mismatch, noise, "Something is adding noise: check cables, grounding and the deck.")
                            : item("noise", "Noise", CheckStatus::Pass, noise));

    // 7. clipping
    if (captureClipped(*in.left, *in.right))
        r.items.push_back(item("clipping", "Clipping", CheckStatus::Mismatch, "The input reached full scale.", "Lower the input gain."));
    else
        r.items.push_back(item("clipping", "Clipping", CheckStatus::Pass, "No clipping."));

    finish(r);
    return r;
}
} // namespace reeltease::calibration
