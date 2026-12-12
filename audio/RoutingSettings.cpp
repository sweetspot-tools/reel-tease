#include "RoutingSettings.h"

#include <juce_core/juce_core.h>

namespace reeltease::audio
{
namespace
{
constexpr int kFormat = 1;

juce::var mappingToVar(const SavedMapping& m)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("backend", juce::String(m.backend));
    o->setProperty("device", juce::String(m.deviceName));
    o->setProperty("left", juce::String(m.left));
    o->setProperty("right", juce::String(m.right));
    return juce::var(o);
}

std::optional<SavedMapping> mappingFromVar(const juce::var& v)
{
    if (!v.isObject())
        return std::nullopt;
    SavedMapping m;
    m.backend = v.getProperty("backend", {}).toString().toStdString();
    m.deviceName = v.getProperty("device", {}).toString().toStdString();
    m.left = v.getProperty("left", {}).toString().toStdString();
    m.right = v.getProperty("right", {}).toString().toStdString();
    if (m.deviceName.empty() || m.left.empty() || m.right.empty())
        return std::nullopt;
    return m;
}
} // namespace

std::string routingToJson(const StoredRouting& routing)
{
    auto* root = new juce::DynamicObject();
    root->setProperty("format", kFormat);
    root->setProperty("sampleRate", routing.sampleRate);
    root->setProperty("output", mappingToVar(routing.output));
    if (routing.returnInput)
        root->setProperty("returnInput", mappingToVar(*routing.returnInput));
    return juce::JSON::toString(juce::var(root)).toStdString();
}

std::optional<StoredRouting> routingFromJson(const std::string& json)
{
    const auto parsed = juce::JSON::parse(juce::String(json));
    if (!parsed.isObject() || static_cast<int>(parsed.getProperty("format", 0)) != kFormat)
        return std::nullopt;

    StoredRouting r;
    const auto output = mappingFromVar(parsed.getProperty("output", {}));
    if (!output)
        return std::nullopt;
    r.output = *output;

    const auto rate = parsed.getProperty("sampleRate", 0.0);
    if (!(static_cast<double>(rate) > 0.0))
        return std::nullopt;
    r.sampleRate = rate;

    if (parsed.hasProperty("returnInput"))
    {
        const auto ret = mappingFromVar(parsed.getProperty("returnInput", {}));
        if (!ret)
            return std::nullopt;
        r.returnInput = *ret;
    }
    return r;
}
} // namespace reeltease::audio
