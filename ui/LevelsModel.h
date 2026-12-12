#pragma once

// Pure logic behind the Levels view (no JUCE): which rows it shows and how gains are written and typed.

#include <cctype>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "CassetteProject.h"
#include "TrimAnalyzer.h"
#include "TrimModel.h"
#include "UiModel.h"

namespace reeltease::ui
{
// "+3.5", "-2.0", "0.0": the sign is always shown, so a boost is never mistaken for a level.
inline std::string formatGain(double db)
{
    const auto tenths = static_cast<long>(std::lround(db * 10.0));
    const auto magnitude = std::labs(tenths);
    return std::string(tenths < 0 ? "-" : tenths > 0 ? "+" : "") + std::to_string(magnitude / 10) + "." + std::to_string(magnitude % 10);
}

// What a user types in a gain field: "3", "+3.5", "-2", "3,5", "3.5 dB". Nothing else; outside the supported range is refused.
inline std::optional<double> parseGain(const std::string& text)
{
    std::string t;
    for (char c : text)
        if (!std::isspace(static_cast<unsigned char>(c)))
            t.push_back(c == ',' ? '.' : c);
    for (const char* unit : {"db", "DB", "Db", "dB"})
        if (t.size() > 2 && t.compare(t.size() - 2, 2, unit) == 0)
        {
            t.resize(t.size() - 2);
            break;
        }
    if (t.empty() || t.size() > 8)
        return std::nullopt;

    std::size_t i = (t[0] == '+' || t[0] == '-') ? 1 : 0;
    bool dot = false;
    bool digit = false;
    for (std::size_t k = i; k < t.size(); ++k)
    {
        if (t[k] == '.' && !dot)
            dot = true;
        else if (std::isdigit(static_cast<unsigned char>(t[k])))
            digit = true;
        else
            return std::nullopt;
    }
    if (!digit)
        return std::nullopt;
    const double value = std::stod(t);
    if (value < kMinGainDb || value > kMaxGainDb)
        return std::nullopt;
    return value;
}

struct LevelsRow
{
    TrackId id;
    std::string label; // "A1", "B3", "U2"
    std::string title;
    std::string peak, rms, lufs; // "--" until measured
    std::string gain;            // current, formatGain
    bool linked = true;
    bool measured = false;
    std::string proposed;        // formatGain of the proposal, empty when there is none for this track
    std::string note;
};

inline std::vector<LevelsRow> levelRows(const CassetteProject& project, const std::map<std::uint64_t, TrackMeasurement>& measured,
                                        const std::optional<TrimProposal>& proposal)
{
    std::vector<LevelsRow> rows;
    const auto add = [&](const std::vector<Track>& list, char letter) {
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const auto& t = list[i];
            LevelsRow r;
            r.id = t.id;
            r.label = std::string(1, letter) + std::to_string(i + 1);
            r.title = t.title;
            r.gain = formatGain(t.gainDb);
            r.linked = t.trimLinked;
            const auto m = measured.find(t.id.value);
            r.measured = m != measured.end() && m->second.valid;
            r.peak = r.rms = r.lufs = "--";
            if (r.measured)
            {
                r.peak = formatLevel(m->second.samplePeakDb);
                r.rms = formatLevel(m->second.rmsDb);
                r.lufs = formatLevel(m->second.lufs);
            }
            else if (m != measured.end())
                r.note = "could not be read to its end";
            if (proposal)
                for (const auto& p : proposal->tracks)
                    if (p.id == t.id)
                    {
                        r.proposed = formatGain(p.gainDb);
                        if (!p.note.empty())
                            r.note = p.note;
                    }
            rows.push_back(std::move(r));
        }
    };
    add(project.sideA.tracks, 'A');
    add(project.sideB.tracks, 'B');
    add(project.unplaced, 'U');
    return rows;
}

// The proposal's gains as controller changes. Linked tracks that were not measured still join the group's new gain, so
// linked tracks always share one value (a boost on one of them is then refused at play time until it is measured).
inline std::vector<TrimChange> changesFrom(const TrimProposal& proposal, const CassetteProject& project)
{
    std::vector<TrimChange> changes;
    for (const auto& p : proposal.tracks)
        changes.push_back({p.id, p.gainDb, p.linked});
    if (proposal.hasLinkedGroup)
        for (const auto* list : {&project.sideA.tracks, &project.sideB.tracks, &project.unplaced})
            for (const auto& t : *list)
            {
                bool covered = false;
                for (const auto& p : proposal.tracks)
                    covered = covered || p.id == t.id;
                if (!covered && t.trimLinked)
                    changes.push_back({t.id, proposal.linkedGainDb, true});
            }
    return changes;
}

// Inputs of the analyzer for every measured, readable track of the project.
inline std::vector<TrimInput> trimInputs(const CassetteProject& project, const std::map<std::uint64_t, TrackMeasurement>& measured)
{
    std::vector<TrimInput> in;
    for (const auto* list : {&project.sideA.tracks, &project.sideB.tracks, &project.unplaced})
        for (const auto& t : *list)
            if (const auto m = measured.find(t.id.value); m != measured.end())
                in.push_back({m->second, t.gainDb, t.trimLinked});
    return in;
}
} // namespace reeltease::ui
