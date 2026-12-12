#include "LevelsComponent.h"

#include <fairy_juce_ui/RackLookAndFeel.h>

#include "TrackMeasurement.h"

namespace reeltease::ui
{
using fairy_juce::RackLookAndFeel;

namespace
{
enum Column
{
    Position = 1,
    Title,
    Peak,
    Rms,
    Lufs,
    Gain,
    Link,
    Proposed,
    Note
};

double defaultTarget(int kindId)
{
    return kindId == 1 ? -1.0 : kindId == 2 ? -18.0 : -16.0;
}

TargetKind kindFor(int id)
{
    return id == 1 ? TargetKind::SamplePeak : id == 2 ? TargetKind::Rms : TargetKind::Lufs;
}
} // namespace

// Measures every track of the project that is not measured yet, one after the other, off the message thread.
class LevelsComponent::Measurer : public juce::Thread
{
public:
    struct Item
    {
        TrackId id;
        std::string path;
    };

    Measurer(LevelsComponent& o, audio::JuceTrackSourceFactory& f, std::vector<Item> i)
        : juce::Thread("Reel Tease level analysis"), owner(&o), factory(f), items(std::move(i))
    {
        startThread();
    }
    ~Measurer() override
    {
        cancel = true;
        stopThread(10000);
    }

    void run() override
    {
        const int total = static_cast<int>(items.size());
        int done = 0;
        for (const auto& item : items)
        {
            if (threadShouldExit() || cancel)
                return;
            Track t;
            t.id = item.id;
            t.path = item.path;
            std::string error;
            TrackMeasurement m;
            m.id = item.id;
            if (auto source = factory.open(t, error))
            {
                const auto result = audio::measureTrack(item.id, *source, &cancel);
                if (!result)
                    return; // cancelled
                m = *result;
            }
            else
                m.valid = false;
            ++done;
            juce::MessageManager::callAsync([owner = owner, m, done, total] {
                if (owner != nullptr)
                    owner->measured(m, done, total);
            });
        }
    }

private:
    juce::Component::SafePointer<LevelsComponent> owner;
    audio::JuceTrackSourceFactory& factory;
    std::vector<Item> items;
    std::atomic<bool> cancel { false };
};

// A gain cell: double-click to type a value.
class LevelsComponent::GainLabel : public juce::Label
{
public:
    GainLabel()
    {
        setEditable(false, true, false);
        setJustificationType(juce::Justification::centredRight);
        setFont(RackLookAndFeel::silkscreenFont(11.0f));
        setColour(juce::Label::textColourId, fairy_juce::colours::amber);
        setColour(juce::TextEditor::backgroundColourId, juce::Colours::black);
        setColour(juce::TextEditor::textColourId, fairy_juce::colours::white);
        setColour(juce::TextEditor::outlineColourId, fairy_juce::colours::amber);
        setColour(juce::TextEditor::highlightColourId, fairy_juce::colours::amber.withAlpha(0.4f));
    }
    std::function<void(const std::string&)> onValue;
    void textWasEdited() override
    {
        if (onValue)
            onValue(getText().toStdString());
    }
};

LevelsComponent::LevelsComponent(ProjectController& c, std::map<std::uint64_t, TrackMeasurement>& r,
                                 audio::JuceTrackSourceFactory& f)
    : controller(c), results(r), factory(f), table("levels", this)
{
    for (auto* x : std::initializer_list<juce::Component*> { &kindBox, &valueEditor, &analyzeButton, &applyButton, &targetLabel,
                                                              &status, &table })
        addAndMakeVisible(*x);

    kindBox.addItem("Sample peak (dBFS)", 1);
    kindBox.addItem("RMS (dBFS)", 2);
    kindBox.addItem("Loudness (LUFS)", 3);
    kindBox.setSelectedId(3, juce::dontSendNotification);
    kindBox.onChange = [this] { kindChanged(); };
    valueEditor.setText(juce::String(defaultTarget(3), 1), false);
    valueEditor.setInputRestrictions(8, "0123456789.,-+");
    valueEditor.onTextChange = [this] { recompute(); };
    analyzeButton.onClick = [this] { analyze(); };
    applyButton.onClick = [this] { apply(); };

    auto& header = table.getHeader();
    header.addColumn("#", Position, 38, 30, 60, juce::TableHeaderComponent::notSortable);
    header.addColumn("TITLE", Title, 150, 80, 400, juce::TableHeaderComponent::notSortable);
    header.addColumn("PEAK", Peak, 52, 40, 80, juce::TableHeaderComponent::notSortable);
    header.addColumn("RMS", Rms, 52, 40, 80, juce::TableHeaderComponent::notSortable);
    header.addColumn("LUFS", Lufs, 52, 40, 80, juce::TableHeaderComponent::notSortable);
    header.addColumn("GAIN dB", Gain, 66, 50, 90, juce::TableHeaderComponent::notSortable);
    header.addColumn("LINK", Link, 62, 50, 90, juce::TableHeaderComponent::notSortable);
    header.addColumn("PROPOSED", Proposed, 70, 50, 100, juce::TableHeaderComponent::notSortable);
    header.addColumn("NOTE", Note, 200, 80, 600, juce::TableHeaderComponent::notSortable);
    table.setRowHeight(26);
    table.setHeaderHeight(24);
    header.setColour(juce::TableHeaderComponent::backgroundColourId, juce::Colour(0xff222224));
    header.setColour(juce::TableHeaderComponent::textColourId, fairy_juce::colours::silkscreen);
    header.setColour(juce::TableHeaderComponent::outlineColourId, juce::Colour(0xff3a3a3d));
    table.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    table.setColour(juce::TableHeaderComponent::textColourId, fairy_juce::colours::silkscreen);

    status.setFont(RackLookAndFeel::silkscreenFont(10.0f));
    status.setColour(juce::Label::textColourId, fairy_juce::colours::silkscreen);
    status.setJustificationType(juce::Justification::centredLeft);

    refresh();
    setSize(780, 440);
}

LevelsComponent::~LevelsComponent() = default;

void LevelsComponent::kindChanged()
{
    valueEditor.setText(juce::String(defaultTarget(kindBox.getSelectedId()), 1), false);
    recompute();
}

void LevelsComponent::analyze()
{
    std::vector<Measurer::Item> items;
    const auto& p = controller.project();
    for (const auto* list : { &p.sideA.tracks, &p.sideB.tracks, &p.unplaced })
        for (const auto& t : *list)
            if (results.find(t.id.value) == results.end() || !results[t.id.value].valid)
                items.push_back({ t.id, t.path });
    if (items.empty())
    {
        status.setText("Everything is measured already.", juce::dontSendNotification);
        return;
    }
    status.setText("Analysing 0/" + juce::String(static_cast<int>(items.size())) + "...", juce::dontSendNotification);
    analyzeButton.setEnabled(false);
    measurer.reset();
    measurer = std::make_unique<Measurer>(*this, factory, std::move(items));
}

void LevelsComponent::measured(TrackMeasurement m, int done, int total)
{
    results[m.id.value] = m;
    status.setText("Analysing " + juce::String(done) + "/" + juce::String(total) + "...", juce::dontSendNotification);
    if (done >= total)
    {
        status.setText("Analysis done.", juce::dontSendNotification);
        analyzeButton.setEnabled(true);
    }
    recompute();
}

void LevelsComponent::refresh()
{
    recompute();
}

void LevelsComponent::recompute()
{
    const auto value = parseGain(valueEditor.getText().toStdString().empty() ? std::string() : valueEditor.getText().toStdString());
    proposal.reset();
    const auto inputs = trimInputs(controller.project(), results);
    if (value && !inputs.empty())
        proposal = analyzeTrim({ kindFor(kindBox.getSelectedId()), *value }, inputs);

    rows = levelRows(controller.project(), results, proposal);
    table.updateContent();
    table.repaint();

    bool differs = false;
    if (proposal)
    {
        const auto& p = controller.project();
        for (const auto& t : proposal->tracks)
            if (const auto* current = p.findTrack(t.id))
                differs = differs || std::abs(current->gainDb - t.gainDb) > 1.0e-9 || current->trimLinked != t.linked;
    }
    applyButton.setEnabled(differs);
    valueEditor.setColour(juce::TextEditor::textColourId, value ? fairy_juce::colours::white : juce::Colour(0xffe8392b));
    valueEditor.applyFontToAllText(valueEditor.getFont());
}

void LevelsComponent::apply()
{
    if (!proposal)
        return;
    controller.applyTrim(changesFrom(*proposal, controller.project())); // one undo step; the controller notifies and we refresh
}

void LevelsComponent::paint(juce::Graphics& g)
{
    g.fillAll(fairy_juce::colours::panel);
    g.setColour(fairy_juce::colours::silkscreen);
    g.setFont(RackLookAndFeel::silkscreenFont(9.0f));
    g.drawText("LINKED TRACKS SHARE ONE GAIN. DOUBLE-CLICK A GAIN TO TYPE IT; CLICK LINK TO DETACH A TRACK.",
               getLocalBounds().removeFromBottom(24).reduced(14, 0), juce::Justification::centredLeft, false);
}

void LevelsComponent::resized()
{
    auto area = getLocalBounds().reduced(14, 12);
    auto top = area.removeFromTop(28);
    targetLabel.setBounds(top.removeFromLeft(54));
    kindBox.setBounds(top.removeFromLeft(170).reduced(0, 1));
    top.removeFromLeft(6);
    valueEditor.setBounds(top.removeFromLeft(70).reduced(0, 1));
    top.removeFromLeft(10);
    analyzeButton.setBounds(top.removeFromLeft(84));
    top.removeFromLeft(6);
    applyButton.setBounds(top.removeFromLeft(84));
    top.removeFromLeft(12);
    status.setBounds(top);
    area.removeFromTop(8);
    area.removeFromBottom(26);
    table.setBounds(area);
}

void LevelsComponent::paintRowBackground(juce::Graphics& g, int row, int w, int h, bool)
{
    g.setColour(row % 2 == 0 ? juce::Colour(0x14ffffff) : juce::Colours::transparentBlack);
    g.fillRect(0, 0, w, h);
}

void LevelsComponent::paintCell(juce::Graphics& g, int row, int column, int w, int h, bool)
{
    if (row < 0 || row >= static_cast<int>(rows.size()))
        return;
    const auto& r = rows[static_cast<std::size_t>(row)];
    g.setFont(RackLookAndFeel::silkscreenFont(10.0f));
    g.setColour(fairy_juce::colours::white);
    auto bounds = juce::Rectangle<int>(0, 0, w, h).reduced(4, 0);

    switch (column)
    {
        case Position: g.setColour(fairy_juce::colours::silkscreen); g.drawText(juce::String(r.label), bounds, juce::Justification::centredLeft, true); break;
        case Title: g.drawText(juce::String::fromUTF8(r.title.c_str()), bounds, juce::Justification::centredLeft, true); break;
        case Peak: g.drawText(juce::String(r.peak), bounds, juce::Justification::centredRight, false); break;
        case Rms: g.drawText(juce::String(r.rms), bounds, juce::Justification::centredRight, false); break;
        case Lufs: g.drawText(juce::String(r.lufs), bounds, juce::Justification::centredRight, false); break;
        case Link:
            g.setColour(r.linked ? fairy_juce::colours::amber : fairy_juce::colours::silkscreen);
            g.drawText(r.linked ? "LINKED" : "DETACHED", bounds, juce::Justification::centred, false);
            break;
        case Proposed:
            g.setColour(fairy_juce::colours::amber);
            g.drawText(juce::String(r.proposed), bounds, juce::Justification::centredRight, false);
            break;
        case Note:
            g.setColour(r.note.empty() ? fairy_juce::colours::silkscreen : fairy_juce::colours::amber);
            g.setFont(RackLookAndFeel::silkscreenFont(8.0f));
            g.drawFittedText(juce::String(r.note), bounds, juce::Justification::centredLeft, 2, 1.0f);
            break;
        default: break;
    }
}

void LevelsComponent::cellClicked(int row, int column, const juce::MouseEvent&)
{
    if (column != Link || row < 0 || row >= static_cast<int>(rows.size()))
        return;
    const auto& r = rows[static_cast<std::size_t>(row)];
    if (r.linked)
        controller.detachTrim(r.id);
    else
        controller.attachTrim(r.id);
}

juce::Component* LevelsComponent::refreshComponentForCell(int row, int column, bool, juce::Component* existing)
{
    if (column != Gain || row < 0 || row >= static_cast<int>(rows.size()))
    {
        delete existing;
        return nullptr;
    }
    auto* label = dynamic_cast<GainLabel*>(existing);
    if (label == nullptr)
    {
        delete existing;
        label = new GainLabel();
    }
    const auto& r = rows[static_cast<std::size_t>(row)];
    label->setText(juce::String(r.gain), juce::dontSendNotification);
    const auto id = r.id;
    label->onValue = [this, id](const std::string& text) {
        if (const auto value = parseGain(text))
            controller.setTrackGain(id, *value);
        else
            recompute(); // not a gain: put the old value back
    };
    return label;
}
} // namespace reeltease::ui
