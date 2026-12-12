#include <catch2/catch_test_macros.hpp>

#include "DeviceRouting.h"

using namespace reeltease::audio;

namespace
{
DeviceProfile interface8()
{
    DeviceProfile d;
    d.backend = "ALSA";
    d.name = "USB Interface";
    d.outputChannelNames = {"Out 1", "Out 2", "Out 3", "Out 4"};
    d.inputChannelNames = {"In 1", "In 2"};
    d.sampleRates = {44100.0, 48000.0, 96000.0};
    d.available = true;
    return d;
}

RoutingRequest request()
{
    RoutingRequest r;
    r.output = ChannelPair{2, 3};
    r.sampleRate = 48000.0;
    return r;
}
} // namespace

TEST_CASE("a valid mapping on an available device is accepted", "[audio][routing]")
{
    const auto v = validateRouting(interface8(), request());
    CHECK(v.ok());
    CHECK(v.problems.empty());
    CHECK(v.sampleRate == 48000.0);
}

TEST_CASE("an unavailable device cannot be armed", "[audio][routing]")
{
    auto d = interface8();
    d.available = false;
    const auto v = validateRouting(d, request());
    CHECK_FALSE(v.ok());
    CHECK(v.has(RoutingProblem::DeviceUnavailable));
}

TEST_CASE("output channels that the device does not have are rejected", "[audio][routing]")
{
    auto r = request();
    r.output = ChannelPair{3, 4};
    const auto v = validateRouting(interface8(), r);
    CHECK_FALSE(v.ok());
    CHECK(v.has(RoutingProblem::OutputChannelUnavailable));
}

TEST_CASE("negative output channels are rejected", "[audio][routing]")
{
    auto r = request();
    r.output = ChannelPair{-1, 0};
    CHECK(validateRouting(interface8(), r).has(RoutingProblem::OutputChannelUnavailable));
}

TEST_CASE("a pair that uses one channel twice is not a stereo pair", "[audio][routing]")
{
    auto r = request();
    r.output = ChannelPair{1, 1};
    CHECK(validateRouting(interface8(), r).has(RoutingProblem::OutputPairInvalid));
}

TEST_CASE("the return input must exist when it is selected", "[audio][routing]")
{
    auto r = request();
    r.returnInput = ChannelPair{0, 1};
    CHECK(validateRouting(interface8(), r).ok());
    r.returnInput = ChannelPair{1, 2};
    CHECK(validateRouting(interface8(), r).has(RoutingProblem::InputChannelUnavailable));
}

TEST_CASE("monitoring the return input to the output is always forbidden", "[audio][routing]")
{
    auto r = request();
    r.returnInput = ChannelPair{0, 1};
    r.monitorReturnToOutput = true;
    const auto v = validateRouting(interface8(), r);
    CHECK_FALSE(v.ok());
    CHECK(v.has(RoutingProblem::MonitoringLoop));
}

TEST_CASE("a sample rate the device does not offer is rejected", "[audio][routing]")
{
    auto r = request();
    r.sampleRate = 88200.0;
    CHECK(validateRouting(interface8(), r).has(RoutingProblem::SampleRateUnsupported));
}

TEST_CASE("all problems are reported together", "[audio][routing]")
{
    auto d = interface8();
    d.available = false;
    RoutingRequest r;
    r.output = ChannelPair{7, 7};
    r.returnInput = ChannelPair{0, 5};
    r.monitorReturnToOutput = true;
    r.sampleRate = 12345.0;
    const auto v = validateRouting(d, r);
    CHECK(v.has(RoutingProblem::DeviceUnavailable));
    CHECK(v.has(RoutingProblem::OutputPairInvalid));
    CHECK(v.has(RoutingProblem::InputChannelUnavailable));
    CHECK(v.has(RoutingProblem::MonitoringLoop));
    CHECK(v.has(RoutingProblem::SampleRateUnsupported));
}

TEST_CASE("sample rate negotiation keeps the project rate when offered", "[audio][routing]")
{
    CHECK(negotiateSampleRate(interface8(), 96000.0) == 96000.0);
}

TEST_CASE("sample rate negotiation falls back to the nearest rate not below, else the highest", "[audio][routing]")
{
    CHECK(negotiateSampleRate(interface8(), 88200.0) == 96000.0);
    CHECK(negotiateSampleRate(interface8(), 192000.0) == 96000.0);
    CHECK(negotiateSampleRate(interface8(), 22050.0) == 44100.0);
}

TEST_CASE("sample rate negotiation on a device with no rates gives nothing", "[audio][routing]")
{
    auto d = interface8();
    d.sampleRates.clear();
    CHECK_FALSE(negotiateSampleRate(d, 48000.0).has_value());
}

TEST_CASE("a saved mapping is found again by device and channel names, not by index", "[audio][routing]")
{
    const auto saved = describeMapping(interface8(), ChannelPair{2, 3});
    CHECK(saved.deviceName == "USB Interface");
    CHECK(saved.backend == "ALSA");
    CHECK(saved.left == "Out 3");
    CHECK(saved.right == "Out 4");

    // The same interface now lists its channels in another order.
    auto reordered = interface8();
    reordered.outputChannelNames = {"Out 4", "Out 3", "Out 2", "Out 1"};
    const auto found = resolveMapping(reordered, saved);
    REQUIRE(found.has_value());
    CHECK(found->left == 1);
    CHECK(found->right == 0);
}

TEST_CASE("a saved mapping that no longer matches the device resolves to nothing", "[audio][routing]")
{
    const auto saved = describeMapping(interface8(), ChannelPair{2, 3});
    auto other = interface8();
    other.name = "Another Interface";
    CHECK_FALSE(resolveMapping(other, saved).has_value());

    auto fewer = interface8();
    fewer.outputChannelNames = {"Out 1", "Out 2"};
    CHECK_FALSE(resolveMapping(fewer, saved).has_value());
}

#include "RoutingSettings.h"

TEST_CASE("routing settings survive a round trip through JSON", "[audio][routing][settings]")
{
    StoredRouting r;
    r.output = describeMapping(interface8(), ChannelPair{2, 3});
    SavedMapping ret;
    ret.backend = "ALSA";
    ret.deviceName = "USB Interface";
    ret.left = "In 1";
    ret.right = "In 2";
    r.returnInput = ret;
    r.sampleRate = 96000.0;

    const auto back = routingFromJson(routingToJson(r));
    REQUIRE(back.has_value());
    CHECK(*back == r);
}

TEST_CASE("routing settings without a return input round trip too", "[audio][routing][settings]")
{
    StoredRouting r;
    r.output = describeMapping(interface8(), ChannelPair{0, 1});
    const auto back = routingFromJson(routingToJson(r));
    REQUIRE(back.has_value());
    CHECK_FALSE(back->returnInput.has_value());
    CHECK(*back == r);
}

TEST_CASE("unreadable or foreign routing files are ignored, not guessed", "[audio][routing][settings]")
{
    CHECK_FALSE(routingFromJson("").has_value());
    CHECK_FALSE(routingFromJson("not json").has_value());
    CHECK_FALSE(routingFromJson("{\"format\": 99}").has_value());
    CHECK_FALSE(routingFromJson("{\"format\": 1, \"sampleRate\": 48000}").has_value());
    CHECK_FALSE(routingFromJson("{\"format\": 1, \"sampleRate\": -1, \"output\": {\"device\":\"d\",\"left\":\"a\",\"right\":\"b\"}}").has_value());
}

TEST_CASE("every routing problem has a readable sentence", "[audio][routing]")
{
    for (auto p : {RoutingProblem::DeviceUnavailable, RoutingProblem::OutputChannelUnavailable, RoutingProblem::OutputPairInvalid,
                   RoutingProblem::InputChannelUnavailable, RoutingProblem::MonitoringLoop, RoutingProblem::SampleRateUnsupported})
    {
        const std::string text = describe(p);
        CHECK(text.size() > 10);
        CHECK(text.back() == '.');
    }
}
