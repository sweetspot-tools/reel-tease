#include "PresetStore.h"

#include <algorithm>

namespace reeltease::presets
{
namespace
{
template <typename T> void sortByName(std::vector<T>& v)
{
    std::sort(v.begin(), v.end(), [](const T& a, const T& b) { return a.name < b.name; });
}

template <typename T, typename F> std::optional<T> findIn(const std::vector<T>& v, const std::string& id, F)
{
    for (const auto& p : v)
        if (p.id == id)
            return p;
    return std::nullopt;
}

bool factoryId(const std::string& id)
{
    for (const auto& p : factoryInterfaces()) if (p.id == id) return true;
    for (const auto& p : factoryDecks()) if (p.id == id) return true;
    for (const auto& p : factoryCassettes()) if (p.id == id) return true;
    return false;
}

void stamp(Provenance& p, const std::string& today)
{
    p.source = Source::User;
    p.date = today;
}
} // namespace

// ---- selection snapshot -----------------------------------------------------------------------------------------------

juce::var toVar(const PresetSelection& s)
{
    auto* o = new juce::DynamicObject();
    json::writeHeader(*o, "preset-selection");
    if (s.interface) o->setProperty("interface", toVar(*s.interface));
    if (s.deck) o->setProperty("deck", toVar(*s.deck));
    if (s.cassette) o->setProperty("cassette", toVar(*s.cassette));
    return juce::var(o);
}

SelectionRead selectionFromVar(const juce::var& v)
{
    SelectionRead r;
    switch (json::checkHeader(v, "preset-selection"))
    {
        case json::Header::Ok: break;
        case json::Header::UnsupportedVersion: r.message = "written by a newer Reel Tease"; return r;
        case json::Header::WrongKind:
        case json::Header::Malformed: r.message = "not a preset selection"; return r;
    }
    if (v.hasProperty("interface"))
    {
        auto x = interfaceFromVar(v["interface"]);
        if (x.status != ReadStatus::Ok) { r.message = "interface: " + x.message; return r; }
        r.selection.interface = x.preset;
    }
    if (v.hasProperty("deck"))
    {
        auto x = deckFromVar(v["deck"]);
        if (x.status != ReadStatus::Ok) { r.message = "deck: " + x.message; return r; }
        r.selection.deck = x.preset;
    }
    if (v.hasProperty("cassette"))
    {
        auto x = cassetteFromVar(v["cassette"]);
        if (x.status != ReadStatus::Ok) { r.message = "cassette: " + x.message; return r; }
        r.selection.cassette = x.preset;
    }
    r.ok = true;
    return r;
}

// ---- store ------------------------------------------------------------------------------------------------------------

PresetStore::PresetStore(juce::File folder) : folder_(std::move(folder))
{
    reload();
}

void PresetStore::reload()
{
    userInterfaces_.clear();
    userDecks_.clear();
    userCassettes_.clear();
    problems_.clear();
    if (folder_ == juce::File() || !folder_.isDirectory())
        return;
    for (const auto& f : folder_.findChildFiles(juce::File::findFiles, false, "*.json"))
    {
        const auto parsed = juce::JSON::parse(f);
        const auto name = f.getFileName().toStdString();
        if (parsed.isVoid())
        {
            problems_.push_back(name + ": not valid JSON");
            continue;
        }
        const auto kind = json::text(parsed, "kind");
        std::string error;
        if (kind == "audio-interface")
        {
            auto r = interfaceFromVar(parsed);
            if (r.status == ReadStatus::Ok && !r.preset.factory && !factoryId(r.preset.id)) userInterfaces_.push_back(r.preset);
            else error = r.status == ReadStatus::Ok ? "not a user preset" : r.message;
        }
        else if (kind == "deck")
        {
            auto r = deckFromVar(parsed);
            if (r.status == ReadStatus::Ok && !r.preset.factory && !factoryId(r.preset.id)) userDecks_.push_back(r.preset);
            else error = r.status == ReadStatus::Ok ? "not a user preset" : r.message;
        }
        else if (kind == "cassette")
        {
            auto r = cassetteFromVar(parsed);
            if (r.status == ReadStatus::Ok && !r.preset.factory && !factoryId(r.preset.id)) userCassettes_.push_back(r.preset);
            else error = r.status == ReadStatus::Ok ? "not a user preset" : r.message;
        }
        else
            error = "not a preset";
        if (!error.empty())
            problems_.push_back(name + ": " + error);
    }
    sortByName(userInterfaces_);
    sortByName(userDecks_);
    sortByName(userCassettes_);
}

std::vector<AudioInterfacePreset> PresetStore::interfaces() const
{
    auto v = factoryInterfaces();
    v.insert(v.end(), userInterfaces_.begin(), userInterfaces_.end());
    return v;
}
std::vector<DeckPreset> PresetStore::decks() const
{
    auto v = factoryDecks();
    v.insert(v.end(), userDecks_.begin(), userDecks_.end());
    return v;
}
std::vector<CassettePreset> PresetStore::cassettes() const
{
    auto v = factoryCassettes();
    v.insert(v.end(), userCassettes_.begin(), userCassettes_.end());
    return v;
}

std::optional<AudioInterfacePreset> PresetStore::interfaceById(const std::string& id) const { return findIn(interfaces(), id, 0); }
std::optional<DeckPreset> PresetStore::deckById(const std::string& id) const { return findIn(decks(), id, 0); }
std::optional<CassettePreset> PresetStore::cassetteById(const std::string& id) const { return findIn(cassettes(), id, 0); }

bool PresetStore::idTaken(const std::string& id) const
{
    return interfaceById(id) || deckById(id) || cassetteById(id);
}

juce::File PresetStore::fileFor(const char* prefix, const std::string& id) const
{
    return folder_.getChildFile(juce::String(prefix) + "-" + juce::String(id) + ".json");
}

namespace
{
bool writeAtomically(const juce::File& target, const juce::var& v, std::string& error)
{
    const auto folder = target.getParentDirectory();
    if (!folder.createDirectory().wasOk())
    {
        error = "cannot create the preset folder";
        return false;
    }
    const auto temp = folder.getChildFile(target.getFileName() + ".tmp");
    if (!temp.replaceWithText(juce::JSON::toString(v, false), false, false, "\n"))
    {
        error = "cannot write the preset";
        return false;
    }
    if (!temp.moveFileTo(target))
    {
        temp.deleteFile();
        error = "cannot replace the preset file";
        return false;
    }
    return true;
}
} // namespace

template <typename T> StoreResult PresetStore::saveImpl(T p, const std::string& today, const char* prefix)
{
    StoreResult r;
    if (folder_ == juce::File())
    {
        r.message = "this store has no folder";
        return r;
    }
    if (p.factory || factoryId(p.id))
    {
        r.message = "factory presets cannot be changed: duplicate it first";
        return r;
    }
    if (!validDate(today) || today.empty())
    {
        r.message = "today's date is needed";
        return r;
    }
    stamp(p.provenance, today);
    if (auto e = validate(p); !e.empty())
    {
        r.message = e;
        return r;
    }
    // The id belongs to one kind of preset.
    const bool sameKindExists = std::string(prefix) == "interface" ? interfaceById(p.id).has_value()
                              : std::string(prefix) == "deck"      ? deckById(p.id).has_value()
                                                                    : cassetteById(p.id).has_value();
    if (idTaken(p.id) && !sameKindExists)
    {
        r.message = "that id is used by another kind of preset";
        return r;
    }
    if (!writeAtomically(fileFor(prefix, p.id), toVar(p), r.message))
        return r;
    reload();
    r.ok = true;
    return r;
}

StoreResult PresetStore::save(AudioInterfacePreset p, const std::string& today) { return saveImpl(std::move(p), today, "interface"); }
StoreResult PresetStore::save(DeckPreset p, const std::string& today) { return saveImpl(std::move(p), today, "deck"); }
StoreResult PresetStore::save(CassettePreset p, const std::string& today) { return saveImpl(std::move(p), today, "cassette"); }

template <typename T>
std::optional<T> PresetStore::duplicateImpl(const T& source, const std::string& today, const std::vector<T>&) const
{
    if (!validDate(today) || today.empty())
        return std::nullopt;
    T copy = source;
    copy.factory = false;
    stamp(copy.provenance, today);
    copy.provenance.note = "copy of " + source.id;
    std::string base = source.id.substr(0, 56) + "-copy";
    std::string id = base;
    for (int n = 2; idTaken(id) && n < 1000; ++n)
        id = base + "-" + std::to_string(n);
    if (idTaken(id))
        return std::nullopt;
    copy.id = id;
    copy.name = source.name.substr(0, 72) + " (copy)";
    return copy;
}

std::optional<AudioInterfacePreset> PresetStore::duplicate(const AudioInterfacePreset& s, const std::string& t) const { return duplicateImpl(s, t, userInterfaces_); }
std::optional<DeckPreset> PresetStore::duplicate(const DeckPreset& s, const std::string& t) const { return duplicateImpl(s, t, userDecks_); }
std::optional<CassettePreset> PresetStore::duplicate(const CassettePreset& s, const std::string& t) const { return duplicateImpl(s, t, userCassettes_); }

StoreResult PresetStore::remove(const std::string& id)
{
    StoreResult r;
    if (factoryId(id))
    {
        r.message = "factory presets cannot be removed";
        return r;
    }
    bool any = false;
    for (const char* prefix : {"interface", "deck", "cassette"})
    {
        const auto f = fileFor(prefix, id);
        if (f.existsAsFile())
            any = f.deleteFile() || any;
    }
    if (!any)
    {
        r.message = "no such user preset";
        return r;
    }
    reload();
    r.ok = true;
    return r;
}

std::string PresetStore::exportText(const AudioInterfacePreset& p) { return juce::JSON::toString(toVar(p), false).toStdString(); }
std::string PresetStore::exportText(const DeckPreset& p) { return juce::JSON::toString(toVar(p), false).toStdString(); }
std::string PresetStore::exportText(const CassettePreset& p) { return juce::JSON::toString(toVar(p), false).toStdString(); }

StoreResult PresetStore::importText(const std::string& text)
{
    StoreResult r;
    const auto parsed = juce::JSON::parse(juce::String::fromUTF8(text.c_str()));
    if (parsed.isVoid())
    {
        r.message = "not valid JSON";
        return r;
    }
    const auto kind = json::text(parsed, "kind");
    const auto refuse = [&](std::string why) { r.message = std::move(why); return r; };
    const auto finish = [&](auto read, const char* prefix) {
        if (read.status == ReadStatus::UnsupportedVersion)
            return refuse("written by a newer Reel Tease");
        if (read.status != ReadStatus::Ok)
            return refuse(read.message);
        auto p = read.preset;
        if (idTaken(p.id))
            return refuse("a preset with this id already exists");
        // An imported preset is the user's; its values keep their own provenance.
        p.factory = false;
        if (p.provenance.source == Source::Factory)
        {
            p.provenance.source = Source::User;
            if (p.provenance.date.empty())
                return refuse("an imported factory-style preset needs a date: save it from a copy");
        }
        if (!writeAtomically(fileFor(prefix, p.id), toVar(p), r.message))
            return r;
        reload();
        r.ok = true;
        return r;
    };
    if (kind == "audio-interface") return finish(interfaceFromVar(parsed), "interface");
    if (kind == "deck") return finish(deckFromVar(parsed), "deck");
    if (kind == "cassette") return finish(cassetteFromVar(parsed), "cassette");
    return refuse("not a preset");
}
} // namespace reeltease::presets
