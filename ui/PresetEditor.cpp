#include "PresetEditor.h"

#include <fairy_juce_ui/RackLookAndFeel.h>

#include "CounterEntry.h"

namespace reeltease::ui
{
using namespace presets;
using fairy_juce::RackLookAndFeel;

namespace
{
juce::String text(const std::string& s) { return juce::String::fromUTF8(s.c_str()); }
}

PresetEditor::PresetEditor(PresetStore& s, std::string t) : store(s), today(std::move(t))
{
    for (auto* x : std::initializer_list<juce::Component*> { &kindBox, &presetBox, &headsBox, &noiseBox, &typeBox, &nameCaption, &valueCaption, &status, &name,
                                                              &value, &duplicate, &save, &remove, &counterCaption, &counterTapeCaption, &counterReadings, &counterTape, &useButton })
        addAndMakeVisible(*x);
    kindBox.addItem("Audio interface", 1);
    kindBox.addItem("Cassette deck", 2);
    kindBox.addItem("Cassette", 3);
    kindBox.onChange = [this] { showKind(static_cast<Kind>(kindBox.getSelectedId() - 1)); };
    presetBox.onChange = [this] { const auto i = presetBox.getSelectedItemIndex(); if (i >= 0 && i < static_cast<int>(ids.size())) load(ids[static_cast<std::size_t>(i)]); };
    headsBox.addItem("Two heads", 1);
    headsBox.addItem("Three heads", 2);
    noiseBox.addItem("No noise reduction", 1);
    noiseBox.addItem("Dolby B", 2);
    noiseBox.addItem("Dolby C", 3);
    noiseBox.addItem("Dolby S", 4);
    noiseBox.addItem("Other", 5);
    typeBox.addItem("Type I (normal)", 1);
    typeBox.addItem("Type II (chrome)", 2);
    typeBox.addItem("Type IV (metal)", 3);
    counterReadings.setMultiLine(true, false);
    counterReadings.setReturnKeyStartsNewLine(true);
    for (auto* l : { &nameCaption, &valueCaption, &status, &counterCaption, &counterTapeCaption })
    {
        l->setFont(RackLookAndFeel::silkscreenFont(10.0f));
        l->setColour(juce::Label::textColourId, fairy_juce::colours::silkscreen);
    }
    status.setColour(juce::Label::textColourId, fairy_juce::colours::amber);
    duplicate.onClick = [this] { duplicateSelected(); };
    save.onClick = [this] { saveSelected(); };
    remove.onClick = [this] { removeSelected(); };
    useButton.onClick = [this] { useInProject(); };
    kindBox.setSelectedId(2, juce::dontSendNotification);
    showKind(Kind::Deck);
    setSize(460, 520);
}

void PresetEditor::showKind(Kind k)
{
    kind = k;
    kindBox.setSelectedId(static_cast<int>(k) + 1, juce::dontSendNotification);
    ids.clear();
    presetBox.clear(juce::dontSendNotification);
    const auto add = [&](const auto& v) {
        int n = 1;
        for (const auto& p : v) { presetBox.addItem(text(p.name) + (p.factory ? "  (factory)" : ""), n++); ids.push_back(p.id); }
    };
    if (k == Kind::Interface) add(store.interfaces());
    else if (k == Kind::Deck) add(store.decks());
    else add(store.cassettes());
    valueCaption.setText(k == Kind::Interface ? "Output at full scale (dBu)" : k == Kind::Deck ? "Level at 0 VU (dBu)" : "Nominal minutes (C90 = 90)", juce::dontSendNotification);
    headsBox.setVisible(k == Kind::Deck);
    noiseBox.setVisible(k == Kind::Deck);
    typeBox.setVisible(k == Kind::Cassette);
    for (auto* x : std::initializer_list<juce::Component*> { &counterCaption, &counterTapeCaption, &counterReadings, &counterTape, &useButton })
        x->setVisible(k == Kind::Deck);
    if (!ids.empty())
        load(ids.front());
    resized();
}

void PresetEditor::select(const std::string& id) { load(id); }

void PresetEditor::load(const std::string& id)
{
    selectedId = id;
    const auto index = static_cast<int>(std::find(ids.begin(), ids.end(), id) - ids.begin());
    if (index < static_cast<int>(ids.size())) presetBox.setSelectedItemIndex(index, juce::dontSendNotification);
    const auto optionalValue = [&](const std::optional<Value>& v) { return v ? juce::String(v->value) : juce::String(); };
    if (kind == Kind::Interface)
    {
        const auto p = store.interfaceById(id);
        if (!p) return;
        canEdit = !p->factory;
        name.setText(text(p->name), false);
        value.setText(optionalValue(p->outputFullScaleDbu), false);
    }
    else if (kind == Kind::Deck)
    {
        const auto p = store.deckById(id);
        if (!p) return;
        canEdit = !p->factory;
        name.setText(text(p->name), false);
        value.setText(optionalValue(p->vuReferenceDbu), false);
        headsBox.setSelectedId(p->heads == HeadConfig::TwoHead ? 1 : 2, juce::dontSendNotification);
        noiseBox.setSelectedId(static_cast<int>(p->noiseReduction) + 1, juce::dontSendNotification);
        counterReadings.setText(p->counter ? juce::String(formatCounterEntry(p->counter->points)) : juce::String(), false);
        counterTape.setText(p->counter ? juce::String(p->counter->cassetteMinutes) : juce::String(), false);
    }
    else
    {
        const auto p = store.cassetteById(id);
        if (!p) return;
        canEdit = !p->factory;
        name.setText(text(p->name), false);
        value.setText(optionalValue(p->nominalMinutes), false);
        typeBox.setSelectedId(p->type == TapeType::TypeI ? 1 : p->type == TapeType::TypeII ? 2 : 3, juce::dontSendNotification);
    }
    for (auto* c : std::initializer_list<juce::Component*> { &name, &value, &headsBox, &noiseBox, &typeBox, &counterReadings, &counterTape })
        c->setEnabled(canEdit);
    useButton.setEnabled(kind == Kind::Deck);
    save.setEnabled(canEdit);
    remove.setEnabled(canEdit);
    status.setText(canEdit ? "" : "Factory presets cannot be changed. Duplicate one to make your own.", juce::dontSendNotification);
}

bool PresetEditor::duplicateSelected()
{
    const auto make = [&](auto source) -> bool {
        if (!source) return false;
        auto copy = store.duplicate(*source, today);
        if (!copy) { status.setText("A copy could not be made.", juce::dontSendNotification); return false; }
        const auto result = store.save(*copy, today);
        status.setText(text(result.ok ? "Copy saved: edit it below." : result.message), juce::dontSendNotification);
        if (!result.ok) return false;
        showKind(kind);
        load(copy->id);
        if (onChanged) onChanged();
        return true;
    };
    if (kind == Kind::Interface) return make(store.interfaceById(selectedId));
    if (kind == Kind::Deck) return make(store.deckById(selectedId));
    return make(store.cassetteById(selectedId));
}

bool PresetEditor::saveSelected()
{
    if (!canEdit) { status.setText("Factory presets cannot be changed.", juce::dontSendNotification); return false; }
    const auto n = name.getText().trim().toStdString();
    const auto typed = value.getText().trim();
    const auto stamp = [&](std::optional<Value>& v) {
        if (typed.isEmpty()) { v.reset(); return true; }
        if (!typed.containsOnly("0123456789.-")) { return false; }
        v = Value{typed.getDoubleValue(), {Source::Manual, today, "entered by the user"}};
        return true;
    };
    StoreResult result;
    bool numberOk = true;
    if (kind == Kind::Interface)
    {
        auto p = store.interfaceById(selectedId);
        if (!p) return false;
        p->name = n;
        numberOk = stamp(p->outputFullScaleDbu);
        if (numberOk) result = store.save(*p, today);
    }
    else if (kind == Kind::Deck)
    {
        auto p = store.deckById(selectedId);
        if (!p) return false;
        p->name = n;
        p->heads = headsBox.getSelectedId() == 2 ? HeadConfig::ThreeHead : HeadConfig::TwoHead;
        p->noiseReduction = static_cast<NoiseReduction>(std::max(0, noiseBox.getSelectedId() - 1));
        numberOk = stamp(p->vuReferenceDbu);
        const auto entry = parseCounterEntry(counterReadings.getText().toStdString());
        if (!entry.ok())
        {
            status.setText(text(entry.error), juce::dontSendNotification);
            return false;
        }
        if (entry.points.empty() && counterTape.getText().trim().isEmpty())
            p->counter.reset();
        else
        {
            const auto minutes = counterTape.getText().trim();
            if (!minutes.containsOnly("0123456789") || minutes.isEmpty())
            {
                status.setText("Say which cassette length the readings were taken on, in minutes.", juce::dontSendNotification);
                return false;
            }
            p->counter = CounterCalibration{entry.points, minutes.getIntValue(), {Source::Manual, today, "read off the deck's counter"}};
        }
        if (numberOk) result = store.save(*p, today);
    }
    else
    {
        auto p = store.cassetteById(selectedId);
        if (!p) return false;
        p->name = n;
        p->type = typeBox.getSelectedId() == 1 ? TapeType::TypeI : typeBox.getSelectedId() == 2 ? TapeType::TypeII : TapeType::TypeIV;
        numberOk = stamp(p->nominalMinutes);
        if (numberOk) result = store.save(*p, today);
    }
    if (!numberOk) { status.setText("The value must be a number.", juce::dontSendNotification); return false; }
    status.setText(result.ok ? "Saved." : text(result.message), juce::dontSendNotification);
    if (result.ok && onChanged) onChanged();
    return result.ok;
}

bool PresetEditor::useInProject()
{
    if (kind != Kind::Deck || !store.deckById(selectedId) || !onUseInProject)
        return false;
    onUseInProject(selectedId);
    status.setText("This deck is now the project's deck.", juce::dontSendNotification);
    return true;
}

bool PresetEditor::removeSelected()
{
    const auto result = store.remove(selectedId);
    status.setText(result.ok ? "Deleted." : text(result.message), juce::dontSendNotification);
    if (result.ok) { showKind(kind); if (onChanged) onChanged(); }
    return result.ok;
}

void PresetEditor::resized()
{
    auto a = getLocalBounds().reduced(14, 12);
    kindBox.setBounds(a.removeFromTop(26));
    a.removeFromTop(6);
    presetBox.setBounds(a.removeFromTop(26));
    a.removeFromTop(10);
    nameCaption.setBounds(a.removeFromTop(16));
    name.setBounds(a.removeFromTop(26));
    a.removeFromTop(6);
    valueCaption.setBounds(a.removeFromTop(16));
    value.setBounds(a.removeFromTop(26));
    a.removeFromTop(6);
    headsBox.setBounds(a.removeFromTop(26));
    typeBox.setBounds(headsBox.getBounds());
    a.removeFromTop(6);
    noiseBox.setBounds(a.removeFromTop(26));
    a.removeFromTop(8);
    counterCaption.setBounds(a.removeFromTop(16));
    counterReadings.setBounds(a.removeFromTop(76));
    a.removeFromTop(6);
    counterTapeCaption.setBounds(a.removeFromTop(16));
    counterTape.setBounds(a.removeFromTop(26));
    a.removeFromTop(8);
    status.setBounds(a.removeFromTop(34));
    auto row = a.removeFromBottom(28);
    duplicate.setBounds(row.removeFromLeft(100));
    row.removeFromLeft(6);
    save.setBounds(row.removeFromLeft(80));
    row.removeFromLeft(6);
    remove.setBounds(row.removeFromLeft(80));
    row.removeFromLeft(6);
    useButton.setBounds(row.removeFromLeft(150));
}

void PresetEditor::paint(juce::Graphics& g)
{
    g.fillAll(fairy_juce::colours::panel);
}
} // namespace reeltease::ui
