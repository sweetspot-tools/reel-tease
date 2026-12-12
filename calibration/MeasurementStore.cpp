#include "MeasurementStore.h"

#include <algorithm>

namespace reeltease::calibration
{
namespace
{
bool sameChain(const presets::PresetSelection& a, const presets::PresetSelection& b)
{
    const auto id = [](const auto& o) { return o ? o->id : std::string(); };
    return id(a.interface) == id(b.interface) && id(a.deck) == id(b.deck) && id(a.cassette) == id(b.cassette);
}
} // namespace

MeasurementStore::MeasurementStore(juce::File folder) : folder_(std::move(folder)) { reload(); }

void MeasurementStore::reload()
{
    records_.clear();
    problems_.clear();
    if (folder_ == juce::File() || !folder_.isDirectory())
        return;
    for (const auto& f : folder_.findChildFiles(juce::File::findFiles, false, "measurement-*.json"))
    {
        const auto parsed = juce::JSON::parse(f);
        const auto name = f.getFileName().toStdString();
        if (parsed.isVoid())
        {
            problems_.push_back(name + ": not valid JSON");
            continue;
        }
        auto r = recordFromVar(parsed);
        if (!r.ok)
        {
            problems_.push_back(name + ": " + r.message);
            continue;
        }
        records_.push_back(std::move(r.record));
    }
    std::sort(records_.begin(), records_.end(), [](const MeasurementRecord& a, const MeasurementRecord& b) {
        return a.date != b.date ? a.date > b.date : a.id > b.id;
    });
}

std::optional<MeasurementRecord> MeasurementStore::byId(const std::string& id) const
{
    for (const auto& r : records_)
        if (r.id == id)
            return r;
    return std::nullopt;
}

std::optional<MeasurementRecord> MeasurementStore::latestValid(const presets::PresetSelection& selection, DeckFlow flow) const
{
    for (const auto& r : records_)
        if (r.status == MeasurementStatus::Valid && r.flow == flow && sameChain(r.selection, selection))
            return r;
    return std::nullopt;
}

std::string MeasurementStore::nextId(const std::string& date) const
{
    std::string digits;
    for (char c : date)
        if (c != '-') digits += c;
    for (int n = 1; n < 1000; ++n)
    {
        char suffix[8];
        std::snprintf(suffix, sizeof suffix, "%03d", n);
        const auto id = "m-" + digits + "-" + suffix;
        if (!byId(id)) return id;
    }
    return "m-" + digits + "-999";
}

MeasurementStore::Result MeasurementStore::save(const MeasurementRecord& record)
{
    Result r;
    if (folder_ == juce::File())
    {
        r.message = "this store has no folder";
        return r;
    }
    if (record.status == MeasurementStatus::Interrupted)
    {
        r.message = "an interrupted calibration is not stored: the previous valid measurement stays";
        return r;
    }
    if (auto e = validate(record); !e.empty())
    {
        r.message = e;
        return r;
    }
    if (byId(record.id))
    {
        r.message = "a measurement with this id already exists; measurements are never rewritten";
        return r;
    }
    if (!folder_.createDirectory().wasOk())
    {
        r.message = "cannot create the measurements folder";
        return r;
    }
    const auto target = folder_.getChildFile("measurement-" + juce::String(record.id) + ".json");
    const auto temp = folder_.getChildFile(target.getFileName() + ".tmp");
    if (!temp.replaceWithText(juce::JSON::toString(toVar(record), false), false, false, "\n") || !temp.moveFileTo(target))
    {
        temp.deleteFile();
        r.message = "cannot write the measurement";
        return r;
    }
    reload();
    r.ok = true;
    return r;
}
} // namespace reeltease::calibration
