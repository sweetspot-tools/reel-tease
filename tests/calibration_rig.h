#pragma once

// A simulated cable and deck for driving the calibration controller in tests: what comes back into the interface,
// given what it sent out, with a delay, a gain, optional swap, hiss, saturation, a feedback loop or nothing at all.

#include <cmath>
#include <memory>
#include <random>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "CalibrationWizardController.h"

namespace calibration_rig
{
using namespace reeltease::calibration;
using namespace reeltease::presets;

struct TempFolder
{
    juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                         .getChildFile("reel-tease-wizard-" + juce::String(juce::Time::currentTimeMillis()) + "-" +
                                       juce::String(juce::Random::getSystemRandom().nextInt64()));
    TempFolder() { dir.deleteRecursively(); }
    ~TempFolder() { dir.deleteRecursively(); }
};

inline PresetSelection chain(bool two)
{
    PresetSelection s;
    s.interface = factoryInterfaces()[0];
    for (const auto& d : factoryDecks())
        if ((d.heads == HeadConfig::TwoHead) == two) s.deck = d;
    s.cassette = factoryCassettes()[0];
    return s;
}

inline RoutingPlan routing()
{
    RoutingPlan r;
    r.outputDevice = r.inputDevice = "Interface";
    r.outputChannels = {0, 1};
    r.inputChannels = {0, 1};
    return r;
}
inline RoutingPlan routingWithMonitoringOff() { return routing(); } // input monitoring is off in the plan

// What comes back into the interface, given what it sent out. The delay is longer than a block, so the input of a block
// depends only on earlier output.
struct Path
{
    enum class Kind { Direct, Silent, Feedback } kind = Kind::Direct;
    std::int64_t delay = 2400;
    double gainDb = -2.0;
    bool swap = false;
    double hissDbfs = -200.0;
    std::int64_t spikeAt = -1; // one sample of full scale on the input (a clipped capture)
    double saturateDbfs = 0.0; // <0: soft saturation (tape)
    double stuckInputDbfs = -200.0; // a constant noise on the input whatever is sent (to prove it is never passed through)
    std::vector<float> sentL, sentR, backL, backR;
    std::mt19937 rng { 3 };

    void input(int n, std::vector<float>& inL, std::vector<float>& inR)
    {
        const double g = std::pow(10.0, gainDb / 20.0);
        const double sat = saturateDbfs < 0.0 ? std::pow(10.0, saturateDbfs / 20.0) : 0.0;
        std::normal_distribution<double> noise(0.0, std::pow(10.0, hissDbfs / 20.0));
        std::normal_distribution<double> stuck(0.0, std::pow(10.0, stuckInputDbfs / 20.0));
        const auto k0 = static_cast<std::int64_t>(backL.size());
        for (int i = 0; i < n; ++i)
        {
            const auto k = k0 + i;
            double l = 0.0, r = 0.0;
            if (kind != Kind::Silent && k >= delay)
            {
                l = sentL[static_cast<std::size_t>(k - delay)] * g;
                r = sentR[static_cast<std::size_t>(k - delay)] * g;
                if (sat > 0.0) { l = sat * std::tanh(l / sat); r = sat * std::tanh(r / sat); }
                if (kind == Kind::Feedback && k >= 2 * delay)
                {
                    l += 0.9 * backL[static_cast<std::size_t>(k - delay)];
                    r += 0.9 * backR[static_cast<std::size_t>(k - delay)];
                }
            }
            if (hissDbfs > -150.0) { l += noise(rng); r += noise(rng); }
            if (k == spikeAt) { l = 1.0; r = 1.0; }
            if (swap) std::swap(l, r);
            backL.push_back(static_cast<float>(l));
            backR.push_back(static_cast<float>(r));
            inL[static_cast<std::size_t>(i)] = static_cast<float>(l + (stuckInputDbfs > -150.0 ? stuck(rng) : 0.0));
            inR[static_cast<std::size_t>(i)] = static_cast<float>(r + (stuckInputDbfs > -150.0 ? stuck(rng) : 0.0));
        }
    }
    void sent(const float* l, const float* r, int n)
    {
        sentL.insert(sentL.end(), l, l + n);
        sentR.insert(sentR.end(), r, r + n);
    }
};

struct Pumped
{
    double peakDbfs = -200.0; // loudest output sample
    int blocks = 0;
};

// Audio blocks until stop() or the limit, polling between blocks.
template <typename Stop>
Pumped pump(CalibrationWizardController& c, Path& path, Stop stop, int maxBlocks = 60000)
{
    Pumped p;
    constexpr int n = 512;
    std::vector<float> inL(n), inR(n), outL(n), outR(n);
    for (int b = 0; b < maxBlocks && !stop(); ++b)
    {
        path.input(n, inL, inR);
        c.process(inL.data(), inR.data(), outL.data(), outR.data(), n);
        path.sent(outL.data(), outR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            const double a = std::max(std::abs(static_cast<double>(outL[static_cast<std::size_t>(i)])), std::abs(static_cast<double>(outR[static_cast<std::size_t>(i)])));
            if (a > 0.0) p.peakDbfs = std::max(p.peakDbfs, 20.0 * std::log10(a));
        }
        ++p.blocks;
        c.poll();
    }
    return p;
}

// Not movable (it holds atomics), so a test owns it through this wrapper, which behaves like the controller itself.
struct Wizard
{
    std::unique_ptr<CalibrationWizardController> p;
    CalibrationWizardController* operator->() const { return p.get(); }
    operator CalibrationWizardController&() const { return *p; }
};

inline Wizard make(bool two)
{
    WizardOptions o;
    o.today = "2026-12-12";
    Wizard w{std::make_unique<CalibrationWizardController>(o)};
    w->setSelection(chain(two));
    w->setRouting(routing());
    return w;
}

// Through to the connect-the-deck step with a good interface.
inline void passInterface(CalibrationWizardController& c)
{
    Path direct;
    direct.gainDb = 0.0;
    REQUIRE(c.next());                     // presets
    REQUIRE(c.next());                     // routing
    REQUIRE(c.step() == WizardStep::InterfaceCheck);
    REQUIRE(c.confirmStart());
    pump(c, direct, [&] { return c.step() != WizardStep::InterfaceCheck; });
    REQUIRE(c.step() == WizardStep::ConnectDeck);
}

inline void toMeasure(CalibrationWizardController& c)
{
    passInterface(c);
    REQUIRE(c.next());                     // connect the deck
    REQUIRE(c.skipAlignment());
    REQUIRE(c.step() == WizardStep::Measure);
}

// A run through the confirmation gate, up to whatever comes after it.
inline void measureThreeHead(CalibrationWizardController& c, Path& path)
{
    REQUIRE(c.confirmStart());
    pump(c, path, [&] { return c.instruction().needsStrongerConfirmation || c.step() != WizardStep::Measure; });
    if (c.step() != WizardStep::Measure)
        return;
    REQUIRE(c.confirmStronger());
    pump(c, path, [&] { return c.step() != WizardStep::Measure; });
}
} // namespace calibration_rig
