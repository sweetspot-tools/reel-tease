#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "PresetStore.h"

using namespace reeltease::presets;

namespace
{
struct TempFolder
{
    // ctest runs every test case in its own process, in parallel: the folder name must be unique to this process.
    juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                         .getChildFile("reel-tease-presets-" + juce::String(juce::Time::currentTimeMillis()) + "-" +
                                       juce::String(juce::Random::getSystemRandom().nextInt64()));
    TempFolder() { dir.deleteRecursively(); }
    ~TempFolder() { dir.deleteRecursively(); }
};

AudioInterfacePreset myInterface()
{
    AudioInterfacePreset p;
    p.id = "my-interface";
    p.name = "My interface";
    p.deviceMatch = "USB Audio";
    p.outputFullScaleDbu = Value{4.0, {Source::Manual, "2026-12-03", "manual, page 12"}};
    p.provenance = {Source::User, "2026-12-03", ""};
    return p;
}
DeckPreset myDeck()
{
    DeckPreset d;
    d.id = "my-deck";
    d.name = "My deck";
    d.heads = HeadConfig::ThreeHead;
    d.noiseReduction = NoiseReduction::DolbyB;
    d.vuReferenceDbu = Value{-6.0, {Source::Measured, "2026-12-04", "calibration 12"}};
    d.provenance = {Source::User, "2026-12-03", ""};
    return d;
}
CassettePreset myTape()
{
    CassettePreset c;
    c.id = "my-tape";
    c.name = "Brand Chrome 90";
    c.type = TapeType::TypeII;
    c.nominalMinutes = Value{90.0, {Source::Manual, "2026-12-03", "printed on the case"}};
    c.realMinutesPerSide = Value{45.5, {Source::Measured, "2026-12-05", "timed"}};
    c.provenance = {Source::User, "2026-12-03", ""};
    return c;
}
} // namespace

TEST_CASE("factory presets are generic, flagged, valid and make no claims about real hardware", "[presets]")
{
    for (const auto& p : factoryInterfaces())
    {
        CHECK(p.factory);
        CHECK(validate(p).empty());
        CHECK_FALSE(p.outputFullScaleDbu.has_value()); // no analog level is assumed
    }
    for (const auto& p : factoryDecks())
    {
        CHECK(p.factory);
        CHECK(validate(p).empty());
        CHECK_FALSE(p.vuReferenceDbu.has_value());
    }
    CHECK(factoryDecks().size() == 2);
    CHECK(factoryDecks()[0].heads != factoryDecks()[1].heads); // both flows are covered
    for (const auto& p : factoryCassettes())
    {
        CHECK(p.factory);
        CHECK(validate(p).empty());
        CHECK_FALSE(p.nominalMinutes.has_value());
    }
}

TEST_CASE("presets round-trip through JSON, provenance included", "[presets]")
{
    const auto i = myInterface();
    const auto ri = interfaceFromVar(juce::JSON::parse(juce::JSON::toString(toVar(i))));
    REQUIRE(ri.status == ReadStatus::Ok);
    CHECK(ri.preset == i);
    CHECK(ri.preset.outputFullScaleDbu->provenance.source == Source::Manual);

    const auto d = myDeck();
    const auto rd = deckFromVar(juce::JSON::parse(juce::JSON::toString(toVar(d))));
    REQUIRE(rd.status == ReadStatus::Ok);
    CHECK(rd.preset == d);
    CHECK(rd.preset.vuReferenceDbu->provenance.note == "calibration 12");

    const auto c = myTape();
    const auto rc = cassetteFromVar(juce::JSON::parse(juce::JSON::toString(toVar(c))));
    REQUIRE(rc.status == ReadStatus::Ok);
    CHECK(rc.preset == c);

    for (const auto& f : factoryDecks())
        CHECK(deckFromVar(toVar(f)).preset == f);
}

TEST_CASE("invalid values are refused, not corrected", "[presets]")
{
    auto i = myInterface();
    i.outputFullScaleDbu->value = 80.0;
    CHECK_FALSE(validate(i).empty());
    CHECK(interfaceFromVar(toVar(i)).status == ReadStatus::Invalid);

    i = myInterface();
    i.id = "Has Spaces";
    CHECK_FALSE(validate(i).empty());
    i = myInterface();
    i.name = "";
    CHECK_FALSE(validate(i).empty());
    i = myInterface();
    i.provenance.date = "2026-13-45";
    CHECK_FALSE(validate(i).empty());
    i = myInterface();
    i.outputFullScaleDbu->provenance.date.clear(); // a manual value must say when
    CHECK_FALSE(validate(i).empty());

    auto d = myDeck();
    d.supportsTypeI = d.supportsTypeII = d.supportsTypeIV = false;
    CHECK_FALSE(validate(d).empty());
    d = myDeck();
    d.vuReferenceDbu->value = std::nan("");
    CHECK_FALSE(validate(d).empty());

    auto c = myTape();
    c.realMinutesPerSide->value = 400.0;
    CHECK_FALSE(validate(c).empty());

    auto v = toVar(myDeck());
    v.getDynamicObject()->setProperty("heads", "five-head");
    CHECK(deckFromVar(v).status == ReadStatus::Invalid);
}

TEST_CASE("unknown fields are ignored; a newer version or another kind is refused for what it is", "[presets]")
{
    auto v = toVar(myDeck());
    v.getDynamicObject()->setProperty("fromTheFuture", 1);
    CHECK(deckFromVar(v).status == ReadStatus::Ok);

    auto future = toVar(myDeck());
    future.getDynamicObject()->setProperty("version", kPresetVersion + 1);
    CHECK(deckFromVar(future).status == ReadStatus::UnsupportedVersion);

    CHECK(deckFromVar(toVar(myTape())).status == ReadStatus::WrongKind);
    CHECK(deckFromVar(juce::var("text")).status == ReadStatus::Invalid);
}

TEST_CASE("every value that is not factory data carries a date", "[presets]")
{
    auto d = myDeck();
    auto v = toVar(d);
    auto* prov = v.getDynamicObject()->getProperty("provenance").getDynamicObject();
    prov->setProperty("date", "");
    CHECK(deckFromVar(v).status == ReadStatus::Invalid); // user data without a date
}

TEST_CASE("factory presets cannot be saved over or removed; a user copy can", "[presets]")
{
    TempFolder tmp;
    PresetStore store(tmp.dir);
    auto factory = factoryDecks()[0];
    CHECK_FALSE(store.save(factory, "2026-12-06").ok);
    auto fake = factory;
    fake.factory = false; // pretending a factory id is a user preset
    CHECK_FALSE(store.save(fake, "2026-12-06").ok);
    CHECK_FALSE(store.remove(factory.id).ok);

    auto copy = store.duplicate(factory, "2026-12-06");
    REQUIRE(copy.has_value());
    CHECK_FALSE(copy->factory);
    CHECK(copy->id == "generic-two-head-copy");
    CHECK(copy->provenance.source == Source::User);
    CHECK(copy->provenance.note == "copy of generic-two-head");
    copy->name = "My two-head";
    copy->vuReferenceDbu = Value{-4.0, {Source::Manual, "2026-12-06", "manual"}};
    REQUIRE(store.save(*copy, "2026-12-06").ok);
    CHECK(store.deckById("generic-two-head")->vuReferenceDbu.has_value() == false); // the factory preset is untouched
    CHECK(store.deckById("generic-two-head-copy")->vuReferenceDbu->value == -4.0);

    const auto second = store.duplicate(factory, "2026-12-06");
    CHECK(second->id == "generic-two-head-copy-2"); // never reuses an id
}

TEST_CASE("user presets are stored, listed after factory ones, edited and removed", "[presets]")
{
    TempFolder tmp;
    {
        PresetStore store(tmp.dir);
        REQUIRE(store.save(myInterface(), "2026-12-07").ok);
        REQUIRE(store.save(myDeck(), "2026-12-07").ok);
        REQUIRE(store.save(myTape(), "2026-12-07").ok);
        CHECK(store.decks().size() == factoryDecks().size() + 1);
        CHECK(store.decks().front().factory);
        CHECK(store.decks().back().id == "my-deck");
    }
    PresetStore again(tmp.dir); // survives a restart
    CHECK(again.deckById("my-deck").has_value());
    CHECK(again.deckById("my-deck")->provenance.date == "2026-12-07"); // an edit is dated when it was made
    CHECK(again.cassetteById("my-tape")->realMinutesPerSide->value == 45.5);

    auto edited = *again.deckById("my-deck");
    edited.noiseReduction = NoiseReduction::DolbyC;
    REQUIRE(again.save(edited, "2026-12-08").ok);
    CHECK(again.deckById("my-deck")->noiseReduction == NoiseReduction::DolbyC);
    CHECK(again.deckById("my-deck")->provenance.date == "2026-12-08");

    REQUIRE(again.remove("my-deck").ok);
    CHECK_FALSE(again.deckById("my-deck").has_value());
    CHECK_FALSE(again.remove("my-deck").ok);
}

TEST_CASE("a save that fails leaves the previous file alone", "[presets]")
{
    TempFolder tmp;
    PresetStore store(tmp.dir);
    REQUIRE(store.save(myDeck(), "2026-12-07").ok);
    auto bad = myDeck();
    bad.vuReferenceDbu->value = 999.0;
    CHECK_FALSE(store.save(bad, "2026-12-08").ok);
    CHECK(store.deckById("my-deck")->vuReferenceDbu->value == -6.0);
    for (const auto& f : tmp.dir.findChildFiles(juce::File::findFiles, false, "*.tmp"))
        FAIL("a temporary file was left behind: " << f.getFileName());
}

TEST_CASE("an id belongs to one kind of preset", "[presets]")
{
    TempFolder tmp;
    PresetStore store(tmp.dir);
    REQUIRE(store.save(myDeck(), "2026-12-07").ok);
    auto clash = myTape();
    clash.id = "my-deck";
    CHECK_FALSE(store.save(clash, "2026-12-07").ok);
}

TEST_CASE("damaged files in the folder are skipped and reported, never deleted", "[presets]")
{
    TempFolder tmp;
    PresetStore store(tmp.dir);
    REQUIRE(store.save(myDeck(), "2026-12-07").ok);
    tmp.dir.getChildFile("broken.json").replaceWithText("{ not json");
    tmp.dir.getChildFile("other.json").replaceWithText("{\"kind\":\"something\",\"version\":1}");
    auto bad = toVar(myTape());
    bad.getDynamicObject()->setProperty("type", "type-xx");
    tmp.dir.getChildFile("badtape.json").replaceWithText(juce::JSON::toString(bad));
    store.reload();
    CHECK(store.deckById("my-deck").has_value());
    CHECK(store.problems().size() == 3);
    CHECK(tmp.dir.getChildFile("broken.json").existsAsFile());
}

TEST_CASE("export and import: round trip, no overwrite, factory-style data becomes the user's", "[presets]")
{
    TempFolder tmp;
    PresetStore a(tmp.dir.getChildFile("a"));
    PresetStore b(tmp.dir.getChildFile("b"));
    REQUIRE(a.save(myDeck(), "2026-12-07").ok);
    const auto text = PresetStore::exportText(*a.deckById("my-deck"));

    REQUIRE(b.importText(text).ok);
    CHECK(b.deckById("my-deck")->vuReferenceDbu->provenance.source == Source::Measured); // values keep their own origin
    CHECK_FALSE(b.importText(text).ok); // the id exists: refused, not overwritten

    CHECK_FALSE(b.importText("nonsense").ok);
    auto future = toVar(myDeck());
    future.getDynamicObject()->setProperty("version", 99);
    CHECK_FALSE(b.importText(juce::JSON::toString(future).toStdString()).ok);

    // a factory preset exported and imported elsewhere is not factory data there
    const auto factoryText = PresetStore::exportText(factoryDecks()[0]);
    CHECK_FALSE(b.importText(factoryText).ok); // its id is taken by the factory preset itself
}

TEST_CASE("a selection snapshot keeps the values it was made with", "[presets]")
{
    PresetSelection s;
    s.interface = myInterface();
    s.deck = myDeck();
    s.cassette = myTape();
    const auto r = selectionFromVar(juce::JSON::parse(juce::JSON::toString(toVar(s))));
    REQUIRE(r.ok);
    CHECK(r.selection == s);

    // the library may change afterwards; the snapshot does not
    TempFolder tmp;
    PresetStore store(tmp.dir);
    REQUIRE(store.save(myDeck(), "2026-12-07").ok);
    auto edited = *store.deckById("my-deck");
    edited.name = "Renamed";
    REQUIRE(store.save(edited, "2026-12-08").ok);
    CHECK(r.selection.deck->name == "My deck");

    PresetSelection partial;
    partial.deck = myDeck();
    CHECK(selectionFromVar(toVar(partial)).selection == partial);

    auto future = toVar(s);
    future.getDynamicObject()->setProperty("version", 7);
    CHECK_FALSE(selectionFromVar(future).ok);
    auto broken = toVar(s);
    broken.getDynamicObject()->setProperty("deck", juce::var("x"));
    CHECK_FALSE(selectionFromVar(broken).ok);
}

TEST_CASE("a store with no folder offers factory data and saves nothing", "[presets]")
{
    PresetStore store{juce::File()};
    CHECK(store.decks().size() == 2);
    CHECK_FALSE(store.save(myDeck(), "2026-12-07").ok);
}
