#pragma once

// Edits the user's own presets: duplicate a factory or user preset, change its name and values, save. Factory presets
// are shown but never changed. A value typed here is saved as the user's own (dated), never as measured.

#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "PresetStore.h"

namespace reeltease::ui
{
class PresetEditor : public juce::Component
{
public:
    enum class Kind { Interface, Deck, Cassette };

    PresetEditor(presets::PresetStore& store, std::string today);

    std::function<void()> onChanged; // the library changed: a copy, a save or a deletion

    void resized() override;
    void paint(juce::Graphics&) override;

    // For tests and the owner.
    void showKind(Kind k);
    void select(const std::string& id);
    bool duplicateSelected();
    bool saveSelected();
    bool removeSelected();
    void setName(const juce::String& n) { name.setText(n, juce::dontSendNotification); }
    void setValue(const juce::String& v) { value.setText(v, juce::dontSendNotification); }
    juce::String statusText() const { return status.getText(); }
    bool editable() const noexcept { return canEdit; }
    juce::String valueLabel() const { return valueCaption.getText(); }

private:
    void fill();
    void load(const std::string& id);

    presets::PresetStore& store;
    std::string today;
    Kind kind = Kind::Deck;
    std::string selectedId;
    bool canEdit = false;

    juce::ComboBox kindBox, presetBox, headsBox, noiseBox, typeBox;
    juce::Label nameCaption { {}, "Name" }, valueCaption { {}, "" }, status;
    juce::TextEditor name, value;
    juce::TextButton duplicate { "Duplicate" }, save { "Save" }, remove { "Delete" };
    std::vector<std::string> ids;
};
} // namespace reeltease::ui
