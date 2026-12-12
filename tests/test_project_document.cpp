#include <catch2/catch_test_macros.hpp>

#include "ProjectDocument.h"
#include "TrimModel.h"

using namespace reeltease;

namespace
{
struct TempDir
{
    juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                         .getChildFile("reel-tease-test-" + juce::Uuid().toString());
    TempDir() { dir.createDirectory(); }
    ~TempDir() { dir.deleteRecursively(); }
};

juce::File fixture(const char* name)
{
    return juce::File(REEL_TEASE_FIXTURES_DIR).getChildFile("project").getChildFile(name);
}

Track makeTrack(CassetteProject& project, const juce::File& file, double seconds, double pause)
{
    Track t;
    t.id = project.allocateTrackId();
    t.path = file.getFullPathName().toStdString();
    t.title = file.getFileNameWithoutExtension().toStdString();
    t.artist = "Artist " + std::to_string(t.id.value);
    t.duration = Duration::fromSeconds(seconds);
    t.transition.pause = Duration::fromSeconds(pause);
    t.transition.previewTail = Duration::fromSeconds(7);
    t.transition.previewIntro = Duration::fromSeconds(9);
    t.fileSizeBytes = 1000 + static_cast<std::int64_t>(t.id.value);
    t.fileModifiedMillis = 1700000000000LL + static_cast<std::int64_t>(t.id.value);
    return t;
}

// Three tracks (two on A, one unplaced) whose files exist under `audioDir`.
CassetteProject sampleProject(const juce::File& audioDir)
{
    audioDir.createDirectory();
    CassetteProject p;
    p.name = "night drive";
    p.sideA.capacity = Duration::fromSeconds(2700);
    p.sideA.preRoll = Duration::fromSeconds(5);
    p.sideA.postRoll = Duration::fromSeconds(3);
    p.sideB.capacity = Duration::fromSeconds(1800);
    for (const auto* name : { "one.wav", "two.wav", "three.wav" })
        audioDir.getChildFile(name).replaceWithText("x");
    p.sideA.tracks.push_back(makeTrack(p, audioDir.getChildFile("one.wav"), 207.250001, 2.0));
    p.sideA.tracks.push_back(makeTrack(p, audioDir.getChildFile("two.wav"), 198.0, 3.5));
    p.unplaced.push_back(makeTrack(p, audioDir.getChildFile("three.wav"), 250.0, 4.0));
    p.presets["cassette"] = R"({"name":"TDK SA 90","type":"II"})";
    return p;
}

std::vector<std::uint64_t> ids(const std::vector<Track>& tracks)
{
    std::vector<std::uint64_t> v;
    for (const auto& t : tracks)
        v.push_back(t.id.value);
    return v;
}
} // namespace

TEST_CASE("a saved project reopens identical", "[persistence]")
{
    TempDir tmp;
    const auto original = sampleProject(tmp.dir.getChildFile("audio"));
    const auto file = tmp.dir.getChildFile("night drive.reeltease");
    REQUIRE(saveProjectAtomically(original, file).ok);

    const auto loaded = loadProject(file);
    REQUIRE(loaded.status == LoadStatus::Ok);
    REQUIRE(loaded.project.has_value());
    const auto& p = *loaded.project;
    CHECK(p.name == "night drive");
    CHECK(ids(p.sideA.tracks) == std::vector<std::uint64_t> { 1, 2 });
    CHECK(ids(p.sideB.tracks).empty());
    CHECK(ids(p.unplaced) == std::vector<std::uint64_t> { 3 });
    CHECK(p.sideA.capacity == Duration::fromSeconds(2700));
    CHECK(p.sideA.preRoll == Duration::fromSeconds(5));
    CHECK(p.sideA.postRoll == Duration::fromSeconds(3));
    CHECK(p.sideB.capacity == Duration::fromSeconds(1800));

    const auto& t = p.sideA.tracks[0];
    CHECK(t.path == original.sideA.tracks[0].path);
    CHECK(t.title == "one");
    CHECK(t.artist == "Artist 1");
    CHECK(t.duration == Duration::fromMicros(207250001)); // exact, no floating-point drift
    CHECK(t.transition.pause == Duration::fromSeconds(2));
    CHECK(t.transition.previewTail == Duration::fromSeconds(7));
    CHECK(t.transition.previewIntro == Duration::fromSeconds(9));
    CHECK(t.fileSizeBytes == 1001);
    CHECK(t.fileModifiedMillis == 1700000000001LL);
    // The snapshot's content survives (its spacing is JSON's business).
    const auto canonical = [](const std::string& json) { return juce::JSON::toString(juce::JSON::parse(json), true); };
    CHECK(canonical(p.presets.at("cassette")) == canonical(original.presets.at("cassette")));

    // Ids allocated after loading never repeat a loaded one.
    auto copy = p;
    CHECK(copy.allocateTrackId().value == 4);
    CHECK(loaded.missingTracks.empty());
}

TEST_CASE("the file is readable JSON with a version", "[persistence]")
{
    TempDir tmp;
    const auto file = tmp.dir.getChildFile("p.reeltease");
    REQUIRE(saveProjectAtomically(sampleProject(tmp.dir.getChildFile("audio")), file).ok);
    const auto parsed = juce::JSON::parse(file.loadFileAsString());
    REQUIRE(parsed.isObject());
    CHECK(parsed["format"].toString() == "reel-tease-project");
    CHECK(static_cast<int>(parsed["version"]) == 3);
    CHECK(file.loadFileAsString().containsChar('\n')); // not squeezed onto one line
}

TEST_CASE("the version 1 golden file still loads", "[persistence]")
{
    const auto loaded = loadProject(fixture("v1-minimal.json"));
    REQUIRE(loaded.status == LoadStatus::Ok);
    const auto& p = *loaded.project;
    CHECK(p.name == "night drive");
    CHECK(ids(p.sideA.tracks) == std::vector<std::uint64_t> { 1, 2 });
    CHECK(ids(p.unplaced) == std::vector<std::uint64_t> { 3 });
    CHECK(p.sideA.tracks[0].duration == Duration::fromMicros(207250001));
    CHECK(p.sideA.preRoll == Duration::fromSeconds(5));
    CHECK(p.presets.count("cassette") == 1);
    // None of its audio files exist here: they are reported, nothing is dropped.
    CHECK(loaded.missingTracks.size() == 3);
}

TEST_CASE("an unknown version is refused and the file is left alone", "[persistence]")
{
    TempDir tmp;
    const auto file = tmp.dir.getChildFile("future.reeltease");
    fixture("v99-future.json").copyFileTo(file);
    const auto before = file.loadFileAsString();

    const auto loaded = loadProject(file);
    CHECK(loaded.status == LoadStatus::UnsupportedVersion);
    CHECK_FALSE(loaded.project.has_value());
    CHECK_FALSE(loaded.message.empty());
    CHECK(file.loadFileAsString() == before);
}

TEST_CASE("malformed files are reported with the reason and never half-loaded", "[persistence]")
{
    TempDir tmp;
    const auto load = [&](const juce::String& text) {
        const auto f = tmp.dir.getChildFile("bad.reeltease");
        f.replaceWithText(text);
        return loadProject(f);
    };
    const auto good = juce::File(REEL_TEASE_FIXTURES_DIR).getChildFile("project/v1-minimal.json").loadFileAsString();

    SECTION("truncated file")
    {
        const auto r = loadProject(fixture("truncated.json"));
        CHECK(r.status == LoadStatus::Malformed);
        CHECK_FALSE(r.project.has_value());
    }
    SECTION("not an object") { CHECK(load("[1, 2, 3]").status == LoadStatus::Malformed); }
    SECTION("wrong format marker") { CHECK(load(good.replace("reel-tease-project", "something-else")).status == LoadStatus::Malformed); }
    SECTION("no version") { CHECK(load(good.replace("\"version\": 1,", "")).status == LoadStatus::Malformed); }
    SECTION("negative duration")
    {
        CHECK(load(good.replace("198000000", "-198000000")).status == LoadStatus::Malformed);
    }
    SECTION("side refers to a track that is not defined")
    {
        const auto r = load(good.replace("\"tracks\": [1, 2]", "\"tracks\": [1, 2, 77]"));
        CHECK(r.status == LoadStatus::Malformed);
        CHECK(r.message.find("77") != std::string::npos);
    }
    SECTION("the same track on two sides")
    {
        CHECK(load(good.replace("\"unplaced\": [3]", "\"unplaced\": [3, 1]")).status == LoadStatus::Malformed);
    }
    SECTION("missing sides") { CHECK(load("{\"format\":\"reel-tease-project\",\"version\":1}").status == LoadStatus::Malformed); }
}

TEST_CASE("a file that does not exist is reported as such", "[persistence]")
{
    TempDir tmp;
    CHECK(loadProject(tmp.dir.getChildFile("nope.reeltease")).status == LoadStatus::NotFound);
}

TEST_CASE("a missing audio file keeps its place in the arrangement", "[persistence]")
{
    TempDir tmp;
    const auto original = sampleProject(tmp.dir.getChildFile("audio"));
    const auto file = tmp.dir.getChildFile("p.reeltease");
    REQUIRE(saveProjectAtomically(original, file).ok);
    tmp.dir.getChildFile("audio/two.wav").deleteFile();

    const auto loaded = loadProject(file);
    REQUIRE(loaded.status == LoadStatus::Ok);
    REQUIRE(loaded.missingTracks.size() == 1);
    CHECK(loaded.missingTracks[0].value == 2);
    // Same arrangement, and the missing entry still carries the path it will be looked for at.
    CHECK(ids(loaded.project->sideA.tracks) == std::vector<std::uint64_t> { 1, 2 });
    CHECK(loaded.project->sideA.tracks[1].path == original.sideA.tracks[1].path);
    CHECK(loaded.project->sideA.tracks[1].title == "two");
}

TEST_CASE("a changed audio file is flagged", "[persistence]")
{
    TempDir tmp;
    auto original = sampleProject(tmp.dir.getChildFile("audio"));
    // Record the real size and time of the files, as inspection would.
    for (auto* list : { &original.sideA.tracks, &original.unplaced })
        for (auto& t : *list)
        {
            const juce::File f(t.path);
            t.fileSizeBytes = f.getSize();
            t.fileModifiedMillis = f.getLastModificationTime().toMilliseconds();
        }
    const auto file = tmp.dir.getChildFile("p.reeltease");
    REQUIRE(saveProjectAtomically(original, file).ok);
    tmp.dir.getChildFile("audio/one.wav").replaceWithText("a different, longer content");

    const auto loaded = loadProject(file);
    REQUIRE(loaded.status == LoadStatus::Ok);
    REQUIRE(loaded.changedTracks.size() == 1);
    CHECK(loaded.changedTracks[0].value == 1);
    CHECK(loaded.missingTracks.empty());
}

TEST_CASE("paths are stored relative and survive moving the project folder", "[persistence]")
{
    TempDir tmp;
    const auto home = tmp.dir.getChildFile("home");
    const auto original = sampleProject(home.getChildFile("audio"));
    const auto file = home.getChildFile("p.reeltease");
    REQUIRE(saveProjectAtomically(original, file).ok);

    const auto stored = juce::JSON::parse(file.loadFileAsString());
    const auto first = stored["tracks"][0];
    CHECK(first["path"].toString() == "audio/one.wav");

    const auto moved = tmp.dir.getChildFile("moved");
    REQUIRE(home.copyDirectoryTo(moved));
    home.deleteRecursively(); // the old absolute paths are gone

    const auto loaded = loadProject(moved.getChildFile("p.reeltease"));
    REQUIRE(loaded.status == LoadStatus::Ok);
    CHECK(loaded.missingTracks.empty());
    CHECK(juce::File(loaded.project->sideA.tracks[0].path) == moved.getChildFile("audio/one.wav"));
}

TEST_CASE("an interrupted save leaves the previous project intact and no stray files", "[persistence]")
{
    TempDir tmp;
    const auto original = sampleProject(tmp.dir.getChildFile("audio"));
    const auto file = tmp.dir.getChildFile("p.reeltease");
    REQUIRE(saveProjectAtomically(original, file).ok);
    const auto before = file.loadFileAsString();

    auto changed = original;
    changed.name = "changed";
    SaveHooks hooks;
    hooks.beforeCommit = [] { return false; }; // the process "dies" after writing, before the rename
    const auto result = saveProjectAtomically(changed, file, hooks);
    CHECK_FALSE(result.ok);
    CHECK(file.loadFileAsString() == before);
    CHECK(loadProject(file).project->name == "night drive");

    juce::StringArray names;
    for (const auto& entry : juce::RangedDirectoryIterator(tmp.dir, false, "*", juce::File::findFiles))
        names.add(entry.getFile().getFileName());
    CHECK(names == juce::StringArray { "p.reeltease" });
}

TEST_CASE("saving over a project keeps the previous version as a backup", "[persistence]")
{
    TempDir tmp;
    auto project = sampleProject(tmp.dir.getChildFile("audio"));
    const auto file = tmp.dir.getChildFile("p.reeltease");
    REQUIRE(saveProjectAtomically(project, file).ok);
    CHECK_FALSE(tmp.dir.getChildFile("p.reeltease.bak").existsAsFile());

    project.name = "second";
    REQUIRE(saveProjectAtomically(project, file).ok);
    CHECK(loadProject(file).project->name == "second");
    const auto backup = tmp.dir.getChildFile("p.reeltease.bak");
    REQUIRE(backup.existsAsFile());
    CHECK(loadProject(backup).project->name == "night drive");
}

TEST_CASE("a track that is in the file but on no side lands in unplaced", "[persistence]")
{
    TempDir tmp;
    const auto f = tmp.dir.getChildFile("p.reeltease");
    auto text = juce::File(REEL_TEASE_FIXTURES_DIR).getChildFile("project/v1-minimal.json").loadFileAsString();
    f.replaceWithText(text.replace("\"unplaced\": [3]", "\"unplaced\": []"));
    const auto loaded = loadProject(f);
    REQUIRE(loaded.status == LoadStatus::Ok);
    CHECK(ids(loaded.project->unplaced) == std::vector<std::uint64_t> { 3 });
    CHECK_FALSE(loaded.warnings.empty());
}

TEST_CASE("an invalid preset snapshot stops the save before anything is written", "[persistence]")
{
    TempDir tmp;
    auto project = sampleProject(tmp.dir.getChildFile("audio"));
    project.presets["deck"] = "{ this is not json";
    const auto file = tmp.dir.getChildFile("p.reeltease");
    CHECK_FALSE(saveProjectAtomically(project, file).ok);
    CHECK_FALSE(file.exists());
}

TEST_CASE("trim survives a save and a load, and old files have none", "[persistence][trim]")
{
    TempDir tmp;
    const auto file = tmp.dir.getChildFile("trim.reeltease");
    auto p = sampleProject(tmp.dir.getChildFile("audio"));
    REQUIRE(setTrackGain(p, p.sideA.tracks[0].id, 3.5));
    REQUIRE(detachTrack(p, p.sideA.tracks[1].id));
    REQUIRE(setTrackGain(p, p.sideA.tracks[1].id, -2.0));
    REQUIRE(saveProjectAtomically(p, file).ok);

    const auto loaded = loadProject(file);
    REQUIRE(loaded.status == LoadStatus::Ok);
    CHECK(loaded.project->sideA.tracks[0].gainDb == 3.5);
    CHECK(loaded.project->sideA.tracks[0].trimLinked);
    CHECK(loaded.project->sideA.tracks[1].gainDb == -2.0);
    CHECK_FALSE(loaded.project->sideA.tracks[1].trimLinked);

    const auto old = loadProject(fixture("v1-minimal.json"));
    REQUIRE(old.status == LoadStatus::Ok);
    for (const auto& t : old.project->sideA.tracks)
    {
        CHECK(t.gainDb == 0.0);
        CHECK(t.trimLinked);
    }
}

TEST_CASE("a gain outside the supported range is refused, not clamped", "[persistence][trim]")
{
    TempDir tmp;
    const auto file = tmp.dir.getChildFile("bad.reeltease");
    REQUIRE(saveProjectAtomically(sampleProject(tmp.dir.getChildFile("audio")), file).ok);
    auto text = file.loadFileAsString();
    text = text.replaceFirstOccurrenceOf("\"gainDb\": 0", "\"gainDb\": 60");
    file.replaceWithText(text);
    CHECK(loadProject(file).status == LoadStatus::Malformed);
}

TEST_CASE("accepted tape preparation survives a save and a load; old files have none", "[persistence][preparation]")
{
    TempDir tmp;
    const auto file = tmp.dir.getChildFile("prep.reeltease");
    auto p = sampleProject(tmp.dir.getChildFile("audio"));
    PreparationSettings s;
    s.gainDb = 2.5;
    s.subsonicFilter = true;
    s.peakControlDb = 1.5;
    s.source = PreparationSource::User;
    p.sideA.tracks[0].preparation = s;
    REQUIRE(saveProjectAtomically(p, file).ok);

    const auto loaded = loadProject(file);
    REQUIRE(loaded.status == LoadStatus::Ok);
    REQUIRE(loaded.project->sideA.tracks[0].preparation.has_value());
    CHECK(*loaded.project->sideA.tracks[0].preparation == s);
    CHECK_FALSE(loaded.project->sideA.tracks[1].preparation.has_value());

    const auto old = loadProject(fixture("v1-minimal.json"));
    REQUIRE(old.status == LoadStatus::Ok);
    for (const auto& t : old.project->sideA.tracks)
        CHECK_FALSE(t.preparation.has_value());
}

TEST_CASE("a preparation outside its ranges is refused, not clamped", "[persistence][preparation]")
{
    TempDir tmp;
    const auto file = tmp.dir.getChildFile("badprep.reeltease");
    auto p = sampleProject(tmp.dir.getChildFile("audio"));
    PreparationSettings s;
    s.peakControlDb = 1.0;
    p.sideA.tracks[0].preparation = s;
    REQUIRE(saveProjectAtomically(p, file).ok);
    auto text = file.loadFileAsString();
    text = text.replaceFirstOccurrenceOf("\"peakControlDb\": 1", "\"peakControlDb\": 9");
    file.replaceWithText(text);
    CHECK(loadProject(file).status == LoadStatus::Malformed);
}
