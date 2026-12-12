#include <catch2/catch_test_macros.hpp>

#include <algorithm>

#include <juce_core/juce_core.h>

#include "M3uExporter.h"

using namespace reeltease;

namespace
{
struct TempDir
{
    juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                         .getNonexistentChildFile("reel-tease-m3u", "", false);
    TempDir() { dir.createDirectory(); }
    ~TempDir() { dir.deleteRecursively(); }
};

Track makeTrack(CassetteProject& p, const juce::File& file, const char* title, const char* artist, double seconds)
{
    Track t;
    t.id = p.allocateTrackId();
    t.path = file.getFullPathName().toStdString();
    t.title = title;
    t.artist = artist;
    t.duration = Duration::fromSeconds(seconds);
    return t;
}

juce::StringArray lines(const juce::File& f)
{
    juce::StringArray a;
    a.addLines(f.loadFileAsString());
    a.removeEmptyStrings();
    return a;
}

bool hasWarning(const ExportResult& r, const char* word)
{
    return std::any_of(r.warnings.begin(), r.warnings.end(),
                       [&](const std::string& w) { return w.find(word) != std::string::npos; });
}
} // namespace

TEST_CASE("one playlist per side, in side order, with UTF-8 titles", "[m3u]")
{
    TempDir t;
    const auto music = t.dir.getChildFile("music");
    music.createDirectory();
    CassetteProject p;
    for (auto n : { "uno.wav", "due.wav", "tre.wav" })
        music.getChildFile(n).replaceWithText("x");
    p.sideA.tracks.push_back(makeTrack(p, music.getChildFile("due.wav"), "Città vuota", "Björk", 200.4));
    p.sideA.tracks.push_back(makeTrack(p, music.getChildFile("uno.wav"), "Uno", "", 61));
    p.sideB.tracks.push_back(makeTrack(p, music.getChildFile("tre.wav"), "Tre", "X", 59.6));

    const auto r = exportM3u8(p, t.dir, "night drive");
    REQUIRE(r.ok);
    REQUIRE(r.written.size() == 2);

    const auto a = lines(t.dir.getChildFile("night drive - side A.m3u8"));
    REQUIRE(a.size() == 5);
    CHECK(a[0] == "#EXTM3U");
    CHECK(a[1] == juce::String::fromUTF8("#EXTINF:200,Björk - Città vuota"));
    CHECK(a[2] == "music/due.wav");
    CHECK(a[3] == "#EXTINF:61,Uno"); // no artist: title only
    CHECK(a[4] == "music/uno.wav");

    const auto b = lines(t.dir.getChildFile("night drive - side B.m3u8"));
    CHECK(b[1] == "#EXTINF:60,X - Tre"); // rounded to the nearest second
    CHECK(hasWarning(r, "gain"));
    CHECK(hasWarning(r, "silence"));
}

TEST_CASE("the base name cannot escape the folder or hold forbidden characters", "[m3u]")
{
    TempDir t;
    CassetteProject p;
    const auto f = t.dir.getChildFile("a.wav");
    f.replaceWithText("x");
    p.sideA.tracks.push_back(makeTrack(p, f, "A", "", 10));

    const auto r = exportM3u8(p, t.dir, "../evil/na:me*?");
    REQUIRE(r.ok);
    REQUIRE(r.written.size() == 1);
    CHECK(r.written[0].getParentDirectory() == t.dir);
    const auto name = r.written[0].getFileName();
    CHECK_FALSE(name.containsAnyOf("/\\:*?\"<>|"));
    CHECK(name.endsWith("side A.m3u8"));

    const auto blank = exportM3u8(p, t.dir, "   ");
    REQUIRE(blank.ok);
    CHECK(blank.written[0].getFileName() == "cassette - side A.m3u8");
}

TEST_CASE("missing files are kept in the list and reported", "[m3u]")
{
    TempDir t;
    CassetteProject p;
    p.sideA.tracks.push_back(makeTrack(p, t.dir.getChildFile("gone.wav"), "Gone", "", 10));

    const auto r = exportM3u8(p, t.dir, "x");
    REQUIRE(r.ok);
    CHECK(lines(r.written[0]).size() == 3);
    CHECK(hasWarning(r, "gone.wav"));
}

TEST_CASE("an empty side writes no file and says so; no tracks at all is an error", "[m3u]")
{
    TempDir t;
    CassetteProject p;
    const auto f = t.dir.getChildFile("a.wav");
    f.replaceWithText("x");
    p.sideB.tracks.push_back(makeTrack(p, f, "A", "", 10));

    const auto r = exportM3u8(p, t.dir, "x");
    REQUIRE(r.ok);
    REQUIRE(r.written.size() == 1);
    CHECK(r.written[0].getFileName() == "x - side B.m3u8");
    CHECK(hasWarning(r, "Side A"));

    const auto none = exportM3u8(CassetteProject {}, t.dir, "x");
    CHECK_FALSE(none.ok);
    CHECK_FALSE(none.error.empty());
}

TEST_CASE("a missing destination folder is an error, not a crash", "[m3u]")
{
    TempDir t;
    CassetteProject p;
    p.sideA.tracks.push_back(makeTrack(p, t.dir.getChildFile("a.wav"), "A", "", 10));
    const auto r = exportM3u8(p, t.dir.getChildFile("nope"), "x");
    CHECK_FALSE(r.ok);
}

TEST_CASE("estimated tape counters are written as comment lines before their track, only when given", "[m3u][counter]")
{
    TempDir t;
    CassetteProject p;
    const auto f = t.dir.getChildFile("a.wav");
    f.replaceWithText("x");
    p.sideA.tracks.push_back(makeTrack(p, f, "One", "", 100));
    p.sideA.tracks.push_back(makeTrack(p, f, "Two", "", 100));

    // without counters, the file is exactly what it was
    REQUIRE(exportM3u8(p, t.dir, "plain").ok);
    const auto plain = lines(t.dir.getChildFile("plain - side A.m3u8"));
    REQUIRE(plain.size() == 5);
    for (const auto& l : plain) CHECK_FALSE(l.contains("counter"));

    ExportCounters c;
    c.sideA = {"~000", "~119"};
    const auto r = exportM3u8(p, t.dir, "counted", &c);
    REQUIRE(r.ok);
    const auto a = lines(t.dir.getChildFile("counted - side A.m3u8"));
    REQUIRE(a.size() == 7);
    CHECK(a[1] == "# tape counter ~000");
    CHECK(a[2] == "#EXTINF:100,One");
    CHECK(a[4] == "# tape counter ~119");
    CHECK(hasWarning(r, "estimates"));

    // empty entries write nothing, a list of the wrong size is ignored
    ExportCounters partial;
    partial.sideA = {"", "~119"};
    REQUIRE(exportM3u8(p, t.dir, "partial", &partial).ok);
    CHECK(lines(t.dir.getChildFile("partial - side A.m3u8")).size() == 6);
    ExportCounters wrong;
    wrong.sideA = {"~000"};
    const auto w = exportM3u8(p, t.dir, "wrong", &wrong);
    CHECK(lines(t.dir.getChildFile("wrong - side A.m3u8")).size() == 5);
    CHECK_FALSE(hasWarning(w, "estimates"));
}
