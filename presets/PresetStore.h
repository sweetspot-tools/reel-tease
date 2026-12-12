#pragma once

// The preset library: immutable factory presets plus the user's own, stored one JSON file per preset. Factory data is
// never written; to change one, make a user copy. Saving is atomic (temporary file, then replace), so a crash never
// leaves a half-written preset. A selection of the three can be snapshotted into a project, so the project keeps the
// values it was calibrated with even if the library changes.

#include <optional>
#include <string>
#include <vector>

#include "CassettePreset.h"

namespace reeltease::presets
{
struct PresetSelection
{
    std::optional<AudioInterfacePreset> interface;
    std::optional<DeckPreset> deck;
    std::optional<CassettePreset> cassette;
    bool operator==(const PresetSelection&) const noexcept = default;
};

// Embedded in projects and calibration records.
juce::var toVar(const PresetSelection& s);
struct SelectionRead
{
    bool ok = false;
    std::string message;
    PresetSelection selection;
};
SelectionRead selectionFromVar(const juce::var& v);

struct StoreResult
{
    bool ok = false;
    std::string message;
};

class PresetStore
{
public:
    // `folder` holds the user's presets; created on first save. Pass an empty File for a store with factory data only.
    explicit PresetStore(juce::File folder);

    // Reads the folder. Files that are not valid presets are skipped and listed in `problems()`; nothing is deleted.
    void reload();
    const std::vector<std::string>& problems() const noexcept { return problems_; }

    std::vector<AudioInterfacePreset> interfaces() const; // factory first, then user presets by name
    std::vector<DeckPreset> decks() const;
    std::vector<CassettePreset> cassettes() const;

    std::optional<AudioInterfacePreset> interfaceById(const std::string& id) const;
    std::optional<DeckPreset> deckById(const std::string& id) const;
    std::optional<CassettePreset> cassetteById(const std::string& id) const;

    // Saves a user preset (new, or an edit of an existing user preset). Refuses factory ids, factory-flagged data and
    // invalid values; the edit is stamped as a user preset dated `today` (YYYY-MM-DD).
    StoreResult save(AudioInterfacePreset p, const std::string& today);
    StoreResult save(DeckPreset p, const std::string& today);
    StoreResult save(CassettePreset p, const std::string& today);

    // A user copy of any preset, with a new id derived from the source's, ready to edit.
    std::optional<AudioInterfacePreset> duplicate(const AudioInterfacePreset& source, const std::string& today) const;
    std::optional<DeckPreset> duplicate(const DeckPreset& source, const std::string& today) const;
    std::optional<CassettePreset> duplicate(const CassettePreset& source, const std::string& today) const;

    StoreResult remove(const std::string& id); // user presets only

    // Import and export of single presets as JSON text. Import makes a user preset (never factory), keeping the values'
    // own provenance; an id that already exists is refused rather than overwritten.
    static std::string exportText(const AudioInterfacePreset& p);
    static std::string exportText(const DeckPreset& p);
    static std::string exportText(const CassettePreset& p);
    StoreResult importText(const std::string& text);

private:
    template <typename T> StoreResult saveImpl(T p, const std::string& today, const char* prefix);
    template <typename T> std::optional<T> duplicateImpl(const T& source, const std::string& today, const std::vector<T>& existing) const;
    juce::File fileFor(const char* prefix, const std::string& id) const;
    bool idTaken(const std::string& id) const;

    juce::File folder_;
    std::vector<AudioInterfacePreset> userInterfaces_;
    std::vector<DeckPreset> userDecks_;
    std::vector<CassettePreset> userCassettes_;
    std::vector<std::string> problems_;
};
} // namespace reeltease::presets
