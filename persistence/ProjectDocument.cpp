#include "ProjectDocument.h"
#include "TrimModel.h"

#include <cmath>
#include <filesystem>
#include <map>
#include <set>

#include "ProjectSchema.h"

namespace reeltease
{
namespace
{
namespace fs = std::filesystem;

fs::path pathOf(const std::string& utf8)
{
    return fs::path(std::u8string(utf8.begin(), utf8.end()));
}

std::string utf8Of(const fs::path& path)
{
    const auto text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}

fs::path canonicalOf(const std::string& utf8)
{
    std::error_code ec;
    auto p = fs::weakly_canonical(pathOf(utf8), ec);
    return ec ? pathOf(utf8) : p;
}

// `path` relative to the project's folder, with forward slashes; empty when there is no such path (other drive).
std::string relativeTo(const juce::File& projectFolder, const std::string& trackPath)
{
    const auto rel = canonicalOf(trackPath).lexically_relative(canonicalOf(projectFolder.getFullPathName().toStdString()));
    return rel.empty() ? std::string() : utf8Of(rel);
}

juce::var micros(Duration d)
{
    return juce::var(static_cast<juce::int64>(d.micros()));
}

juce::var sideToVar(const TapeSide& side)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("capacityMicros", micros(side.capacity));
    o->setProperty("preRollMicros", micros(side.preRoll));
    o->setProperty("postRollMicros", micros(side.postRoll));
    juce::Array<juce::var> ids;
    for (const auto& t : side.tracks)
        ids.add(juce::var(static_cast<juce::int64>(t.id.value)));
    o->setProperty("tracks", ids);
    return juce::var(o);
}

juce::var trackToVar(const Track& t, const juce::File& projectFolder)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("id", juce::var(static_cast<juce::int64>(t.id.value)));
    const auto relative = relativeTo(projectFolder, t.path);
    o->setProperty("path", juce::String::fromUTF8((relative.empty() ? t.path : relative).c_str()));
    o->setProperty("absolutePath", juce::String::fromUTF8(t.path.c_str()));
    o->setProperty("title", juce::String::fromUTF8(t.title.c_str()));
    o->setProperty("artist", juce::String::fromUTF8(t.artist.c_str()));
    o->setProperty("durationMicros", micros(t.duration));
    o->setProperty("pauseMicros", micros(t.transition.pause));
    o->setProperty("previewTailMicros", micros(t.transition.previewTail));
    o->setProperty("previewIntroMicros", micros(t.transition.previewIntro));
    o->setProperty("gainDb", t.gainDb);
    o->setProperty("trimLinked", t.trimLinked);
    if (t.clippingOverride)
        o->setProperty("clippingOverride", true);
    if (t.preparation)
    {
        const auto& p = *t.preparation;
        auto* prep = new juce::DynamicObject();
        prep->setProperty("bypass", p.bypass);
        prep->setProperty("gainDb", p.gainDb);
        prep->setProperty("subsonicFilter", p.subsonicFilter);
        prep->setProperty("toneTiltDb", p.toneTiltDb);
        prep->setProperty("glueAmount", p.glueAmount);
        prep->setProperty("peakControlDb", p.peakControlDb);
        prep->setProperty("source", p.source == PreparationSource::User ? "user" : "proposal");
        o->setProperty("preparation", juce::var(prep));
    }
    o->setProperty("fileSizeBytes", juce::var(static_cast<juce::int64>(t.fileSizeBytes)));
    o->setProperty("fileModifiedMillis", juce::var(static_cast<juce::int64>(t.fileModifiedMillis)));
    return juce::var(o);
}

// ---- loading -------------------------------------------------------------------------------------------------------

struct Refusal
{
    LoadStatus status;
    std::string message;
};

[[noreturn]] void refuse(std::string message, LoadStatus status = LoadStatus::Malformed)
{
    throw Refusal { status, std::move(message) };
}

const juce::var& member(const juce::var& object, const char* name, const std::string& where)
{
    if (auto* o = object.getDynamicObject())
        if (o->hasProperty(name))
            return o->getProperty(name);
    refuse("missing \"" + std::string(name) + "\" in " + where);
}

bool has(const juce::var& object, const char* name)
{
    auto* o = object.getDynamicObject();
    return o != nullptr && o->hasProperty(name);
}

std::int64_t integer(const juce::var& v, const std::string& what)
{
    if (v.isInt() || v.isInt64())
        return static_cast<std::int64_t>(static_cast<juce::int64>(v));
    if (v.isDouble())
    {
        const double d = v;
        if (std::isfinite(d) && d == std::floor(d) && std::abs(d) < 9.0e15)
            return static_cast<std::int64_t>(d);
    }
    refuse(what + " is not a whole number");
}

std::string text(const juce::var& v, const std::string& what)
{
    if (!v.isString())
        refuse(what + " is not text");
    return v.toString().toStdString();
}

Duration duration(const juce::var& object, const char* name, const std::string& where)
{
    const auto value = integer(member(object, name, where), "\"" + std::string(name) + "\" in " + where);
    if (value < 0)
        refuse("\"" + std::string(name) + "\" in " + where + " is negative");
    return Duration::fromMicros(value);
}

std::int64_t optionalInteger(const juce::var& object, const char* name, const std::string& where)
{
    return has(object, name) ? integer(object[name], "\"" + std::string(name) + "\" in " + where) : 0;
}

struct SideData
{
    TapeSide side;
    std::vector<TrackId> ids;
};

SideData readSide(const juce::var& root, const char* name)
{
    const std::string where = std::string("side ") + name;
    const auto& v = member(member(root, "sides", "the project"), name, "\"sides\"");
    SideData d;
    d.side.capacity = duration(v, "capacityMicros", where);
    d.side.preRoll = duration(v, "preRollMicros", where);
    d.side.postRoll = duration(v, "postRollMicros", where);
    const auto& list = member(v, "tracks", where);
    if (!list.isArray())
        refuse("\"tracks\" in " + where + " is not a list");
    for (const auto& id : *list.getArray())
        d.ids.push_back(TrackId { static_cast<std::uint64_t>(integer(id, "a track id in " + where)) });
    return d;
}

Track readTrack(const juce::var& v, const juce::File& projectFolder, bool& missing, bool& changed)
{
    if (!v.isObject())
        refuse("a track entry is not an object");
    Track t;
    const auto id = integer(member(v, "id", "a track"), "a track id");
    if (id < 1)
        refuse("a track id is not positive");
    t.id = TrackId { static_cast<std::uint64_t>(id) };
    const auto where = "track " + std::to_string(id);
    t.title = text(member(v, "title", where), "\"title\" in " + where);
    t.artist = has(v, "artist") ? text(v["artist"], "\"artist\" in " + where) : std::string();
    t.duration = duration(v, "durationMicros", where);
    t.transition.pause = duration(v, "pauseMicros", where);
    t.transition.previewTail = duration(v, "previewTailMicros", where);
    t.transition.previewIntro = duration(v, "previewIntroMicros", where);
    if (has(v, "gainDb"))
    {
        const auto& g = v["gainDb"];
        if (!(g.isInt() || g.isInt64() || g.isDouble()))
            refuse("\"gainDb\" in " + where + " is not a number");
        const double gain = g;
        if (!std::isfinite(gain) || gain < kMinGainDb || gain > kMaxGainDb)
            refuse("\"gainDb\" in " + where + " is outside " + std::to_string(static_cast<int>(kMinGainDb)) + " to +" +
                   std::to_string(static_cast<int>(kMaxGainDb)) + " dB");
        t.gainDb = gain;
    }
    if (has(v, "trimLinked"))
    {
        if (!v["trimLinked"].isBool())
            refuse("\"trimLinked\" in " + where + " is not true or false");
        t.trimLinked = static_cast<bool>(v["trimLinked"]);
    }
    if (has(v, "clippingOverride"))
    {
        if (!v["clippingOverride"].isBool())
            refuse("\"clippingOverride\" in " + where + " is not true or false");
        t.clippingOverride = static_cast<bool>(v["clippingOverride"]);
    }
    if (has(v, "preparation"))
    {
        const auto& pv = v["preparation"];
        if (!pv.isObject())
            refuse("\"preparation\" in " + where + " is not an object");
        const auto number = [&](const char* key, double fallback) {
            if (!pv.hasProperty(key))
                return fallback;
            const auto& x = pv[key];
            if (!(x.isInt() || x.isInt64() || x.isDouble()))
                refuse(std::string("\"") + key + "\" of the preparation in " + where + " is not a number");
            const double d = x;
            return d;
        };
        PreparationSettings p;
        p.gainDb = number("gainDb", 0.0);
        p.toneTiltDb = number("toneTiltDb", 0.0);
        p.glueAmount = number("glueAmount", 0.0);
        p.peakControlDb = number("peakControlDb", 0.0);
        p.bypass = pv.hasProperty("bypass") && static_cast<bool>(pv["bypass"]);
        p.subsonicFilter = pv.hasProperty("subsonicFilter") && static_cast<bool>(pv["subsonicFilter"]);
        p.source = pv.hasProperty("source") && pv["source"].toString() == "user" ? PreparationSource::User : PreparationSource::Proposal;
        if (!p.valid())
            refuse("the preparation in " + where + " is outside the supported ranges");
        t.preparation = p;
    }
    t.fileSizeBytes = optionalInteger(v, "fileSizeBytes", where);
    t.fileModifiedMillis = optionalInteger(v, "fileModifiedMillis", where);

    // Where the file is: next to the project first (so a moved project folder keeps working), then where it was.
    const auto relative = text(member(v, "path", where), "\"path\" in " + where);
    const auto absolute = has(v, "absolutePath") ? text(v["absolutePath"], "\"absolutePath\" in " + where) : relative;
    const bool relativeIsRelative = pathOf(relative).is_relative();
    const auto fromProject =
        relativeIsRelative ? juce::File(projectFolder.getFullPathName() + "/" + juce::String::fromUTF8(relative.c_str()))
                           : juce::File(juce::String::fromUTF8(relative.c_str()));
    const juce::File fallback(juce::String::fromUTF8(absolute.c_str()));
    juce::File chosen = fromProject;
    if (fromProject.existsAsFile())
        chosen = fromProject;
    else if (fallback.existsAsFile())
        chosen = fallback;
    missing = !chosen.existsAsFile();
    changed = false;
    if (!missing && t.fileSizeBytes > 0)
        changed = chosen.getSize() != t.fileSizeBytes ||
                  (t.fileModifiedMillis > 0 && chosen.getLastModificationTime().toMilliseconds() != t.fileModifiedMillis);
    t.path = (missing ? (relativeIsRelative ? fromProject : fallback) : chosen).getFullPathName().toStdString();
    // A missing file keeps the best path it can be looked for at: the project-relative one when the entry has one.
    if (missing && !relativeIsRelative)
        t.path = absolute;
    return t;
}
} // namespace

SaveResult saveProjectAtomically(const CassetteProject& project, const juce::File& file, const SaveHooks& hooks)
{
    const auto folder = file.getParentDirectory();

    auto* root = new juce::DynamicObject();
    juce::var rootVar(root);
    root->setProperty("format", schema::kFormat);
    root->setProperty("version", schema::kCurrentVersion);
    root->setProperty("name", juce::String::fromUTF8(project.name.c_str()));

    std::uint64_t highest = 0;
    juce::Array<juce::var> tracks;
    for (const auto* list : { &project.sideA.tracks, &project.sideB.tracks, &project.unplaced })
        for (const auto& t : *list)
        {
            highest = std::max(highest, t.id.value);
            tracks.add(trackToVar(t, folder));
        }
    root->setProperty("nextTrackId", juce::var(static_cast<juce::int64>(highest + 1)));

    auto* sides = new juce::DynamicObject();
    sides->setProperty("A", sideToVar(project.sideA));
    sides->setProperty("B", sideToVar(project.sideB));
    root->setProperty("sides", juce::var(sides));

    juce::Array<juce::var> unplaced;
    for (const auto& t : project.unplaced)
        unplaced.add(juce::var(static_cast<juce::int64>(t.id.value)));
    root->setProperty("unplaced", unplaced);
    root->setProperty("tracks", tracks);

    auto* presets = new juce::DynamicObject();
    juce::var presetsVar(presets); // owns it from here, so the early return below does not leak it
    for (const auto& [kind, jsonText] : project.presets)
    {
        juce::var parsed;
        if (!juce::JSON::parse(juce::String::fromUTF8(jsonText.c_str()), parsed).wasOk())
            return { false, "The " + kind + " preset snapshot is not valid JSON; nothing was saved." };
        presets->setProperty(juce::Identifier(juce::String::fromUTF8(kind.c_str())), parsed);
    }
    root->setProperty("presets", presetsVar);

    if (!folder.createDirectory().wasOk())
        return { false, "Cannot create the folder " + folder.getFullPathName().toStdString() };

    juce::TemporaryFile temporary(file);
    if (!temporary.getFile().replaceWithText(juce::JSON::toString(rootVar, false), false, false, "\n"))
        return { false, "Cannot write " + temporary.getFile().getFullPathName().toStdString() };
    if (hooks.beforeCommit && !hooks.beforeCommit())
        return { false, "Save abandoned before replacing the project." }; // the temporary file is deleted on exit

    if (file.existsAsFile())
        file.copyFileTo(file.getSiblingFile(file.getFileName() + ".bak"));
    if (!temporary.overwriteTargetFileWithTemporary())
        return { false, "Cannot replace " + file.getFullPathName().toStdString() };
    return { true, {} };
}

LoadResult loadProject(const juce::File& file)
{
    LoadResult result;
    if (!file.existsAsFile())
    {
        result.status = LoadStatus::NotFound;
        result.message = "File not found: " + file.getFullPathName().toStdString();
        return result;
    }
    try
    {
        juce::var root;
        if (const auto parsed = juce::JSON::parse(file.loadFileAsString(), root); !parsed.wasOk())
            refuse("not valid JSON: " + parsed.getErrorMessage().toStdString());
        if (!root.isObject())
            refuse("the file is not a project (top level is not an object)");
        if (text(member(root, "format", "the project"), "\"format\"") != schema::kFormat)
            refuse("the file is not a Reel Tease project");
        const auto version = integer(member(root, "version", "the project"), "\"version\"");
        if (version > schema::kCurrentVersion)
            refuse("this project was saved by a newer Reel Tease (format version " + std::to_string(version) +
                       "); it is left untouched",
                   LoadStatus::UnsupportedVersion);
        if (version < 1)
            refuse("invalid format version " + std::to_string(version));

        CassetteProject project;
        project.name = has(root, "name") ? text(root["name"], "\"name\"") : std::string();

        // Tracks by id, then the lists that say where each one is.
        const auto& trackList = member(root, "tracks", "the project");
        if (!trackList.isArray())
            refuse("\"tracks\" is not a list");
        std::map<std::uint64_t, Track> byId;
        std::set<std::uint64_t> missing, changed;
        for (const auto& entry : *trackList.getArray())
        {
            bool isMissing = false, isChanged = false;
            auto t = readTrack(entry, file.getParentDirectory(), isMissing, isChanged);
            if (!byId.emplace(t.id.value, t).second)
                refuse("track " + std::to_string(t.id.value) + " is defined twice");
            if (isMissing)
                missing.insert(t.id.value);
            else if (isChanged)
                changed.insert(t.id.value);
        }

        std::set<std::uint64_t> used;
        const auto place = [&](const std::vector<TrackId>& ids, std::vector<Track>& into) {
            for (auto id : ids)
            {
                const auto it = byId.find(id.value);
                if (it == byId.end())
                    refuse("track " + std::to_string(id.value) + " is used but not defined");
                used.insert(id.value);
                into.push_back(it->second);
            }
        };
        auto a = readSide(root, "A");
        auto b = readSide(root, "B");
        project.sideA = std::move(a.side);
        project.sideB = std::move(b.side);
        place(a.ids, project.sideA.tracks);
        place(b.ids, project.sideB.tracks);

        std::vector<TrackId> unplacedIds;
        const auto& unplacedList = member(root, "unplaced", "the project");
        if (!unplacedList.isArray())
            refuse("\"unplaced\" is not a list");
        for (const auto& id : *unplacedList.getArray())
            unplacedIds.push_back(TrackId { static_cast<std::uint64_t>(integer(id, "a track id in \"unplaced\""))});
        place(unplacedIds, project.unplaced);

        for (const auto& [id, track] : byId)
            if (!used.count(id))
            {
                project.unplaced.push_back(track);
                result.warnings.push_back("Track " + std::to_string(id) + " (" + track.title +
                                          ") was on no side; it is now unplaced.");
            }

        try
        {
            project.validate();
        }
        catch (const std::invalid_argument& e)
        {
            refuse(e.what());
        }

        if (has(root, "presets"))
        {
            const auto& presets = root["presets"];
            if (!presets.isObject())
                refuse("\"presets\" is not an object");
            for (const auto& property : presets.getDynamicObject()->getProperties())
                project.presets[property.name.toString().toStdString()] = juce::JSON::toString(property.value, true).toStdString();
        }

        for (const auto* list : { &project.sideA.tracks, &project.sideB.tracks, &project.unplaced })
            for (const auto& t : *list)
            {
                project.reserve(t.id);
                if (missing.count(t.id.value))
                    result.missingTracks.push_back(t.id);
                else if (changed.count(t.id.value))
                    result.changedTracks.push_back(t.id);
            }
        if (has(root, "nextTrackId"))
        {
            const auto next = integer(root["nextTrackId"], "\"nextTrackId\"");
            if (next >= 1)
                project.reserve(TrackId { static_cast<std::uint64_t>(next - 1) });
        }

        result.status = LoadStatus::Ok;
        result.project = std::move(project);
    }
    catch (const Refusal& r)
    {
        result.status = r.status;
        result.message = r.message;
        result.project.reset();
        result.missingTracks.clear();
        result.changedTracks.clear();
    }
    catch (const std::invalid_argument& e)
    {
        result.status = LoadStatus::Malformed;
        result.message = e.what();
        result.project.reset();
    }
    return result;
}
} // namespace reeltease
