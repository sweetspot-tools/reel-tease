#include "PreparePanel.h"

#include <fairy_juce_ui/RackLookAndFeel.h>

#include "LevelsModel.h"
#include "TrackMeasurement.h"

namespace reeltease::ui
{
using fairy_juce::RackLookAndFeel;
using namespace preparation;

namespace
{
enum Column
{
    Position = 1,
    Title,
    State,
    Lufs,
    Gain,
    Peak,
    Margin,
    Why
};

juce::Colour colourFor(PreparationClass c, bool analysed)
{
    if (!analysed)
        return fairy_juce::colours::silkscreen;
    switch (c)
    {
        case PreparationClass::Ready: return juce::Colour(0xff7fc97f);
        case PreparationClass::Adapt: return fairy_juce::colours::amber;
        case PreparationClass::Finish: return juce::Colour(0xff6fb1e8);
        case PreparationClass::Warning: return juce::Colour(0xffe8392b);
    }
    return fairy_juce::colours::white;
}

juce::String text(const std::string& s)
{
    return juce::String::fromUTF8(s.c_str());
}
} // namespace

class PreparePanel::Analyzer : public juce::Thread
{
public:
    struct Item
    {
        Track track;
    };

    Analyzer(PreparePanel& o, audio::JuceTrackSourceFactory& f, int t, std::vector<Item> i)
        : juce::Thread("Reel Tease preparation analysis"), owner(&o), factory(f), token(t), items(std::move(i))
    {
        startThread();
    }
    ~Analyzer() override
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
            std::string error;
            TrackMeasurement m;
            m.id = item.track.id;
            if (auto source = factory.open(item.track, error))
            {
                const auto result = audio::measureTrack(item.track.id, *source, &cancel);
                if (!result)
                    return;
                m = *result;
            }
            else
                m.valid = false;
            auto evidence = makeEvidence(m, item.track, 1.0);
            ++done;
            juce::MessageManager::callAsync([owner = owner, token = token, evidence, done, total] {
                if (owner != nullptr)
                    owner->analysed(token, evidence, done, total);
            });
        }
    }

private:
    juce::Component::SafePointer<PreparePanel> owner;
    audio::JuceTrackSourceFactory& factory;
    int token;
    std::vector<Item> items;
    std::atomic<bool> cancel { false };
};

class PreparePanel::GainLabel : public juce::Label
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
    }
    std::function<void(const std::string&)> onValue;
    void textWasEdited() override
    {
        if (onValue)
            onValue(getText().toStdString());
    }
};

PreparePanel::PreparePanel(preparation::PrepareController& p, ProjectController& proj, audio::JuceTrackSourceFactory& f)
    : prepare(p), project(proj), factory(f), table("prepare", this)
{
    for (auto* x : std::initializer_list<juce::Component*> { &analyzeButton, &cancelButton, &prepareButton, &applyButton, &applyOneButton,
                                                              &clearButton, &allowButton, &gentle, &normal, &strong, &recording, &original,
                                                              &preparedButton, &status, &calibration, &listenLabel, &details, &table })
        addAndMakeVisible(*x);

    analyzeButton.onClick = [this] { startAnalysis(); };
    cancelButton.onClick = [this] { cancelAnalysis(); };
    prepareButton.onClick = [this] { prepare.prepareAll(); rebuild(); };
    applyButton.onClick = [this] { applyAll(); };
    applyOneButton.onClick = [this] {
        if (selected >= 0 && selected < static_cast<int>(rows.size()))
            prepare.applyTo(rows[static_cast<std::size_t>(selected)].id);
    };
    clearButton.onClick = [this] {
        if (selected >= 0 && selected < static_cast<int>(rows.size()))
            prepare.clear(rows[static_cast<std::size_t>(selected)].id);
    };
    allowButton.onClick = [this] {
        if (selected < 0 || selected >= static_cast<int>(rows.size()))
            return;
        const auto id = rows[static_cast<std::size_t>(selected)].id;
        const bool allowed = project.project().sideA.tracks.end() != std::find_if(project.project().sideA.tracks.begin(),
                                 project.project().sideA.tracks.end(), [&](const Track& t) { return t.id == id && t.clippingOverride; }) ||
                             project.project().sideB.tracks.end() != std::find_if(project.project().sideB.tracks.begin(),
                                 project.project().sideB.tracks.end(), [&](const Track& t) { return t.id == id && t.clippingOverride; });
        prepare.allowClipping(id, !allowed);
    };

    for (auto* b : { &gentle, &normal, &strong, &recording, &original, &preparedButton })
        b->setClickingTogglesState(false);
    gentle.onClick = [this] { setStrength(Strength::Gentle); };
    normal.onClick = [this] { setStrength(Strength::Normal); };
    strong.onClick = [this] { setStrength(Strength::Strong); };
    recording.onClick = [this] { setListen(Listen::Recording); };
    original.onClick = [this] { setListen(Listen::Original); };
    preparedButton.onClick = [this] { setListen(Listen::Prepared); };

    auto& header = table.getHeader();
    header.addColumn("#", Position, 36, 30, 60, juce::TableHeaderComponent::notSortable);
    header.addColumn("TITLE", Title, 150, 80, 400, juce::TableHeaderComponent::notSortable);
    header.addColumn("STATE", State, 96, 70, 140, juce::TableHeaderComponent::notSortable);
    header.addColumn("LUFS", Lufs, 50, 40, 80, juce::TableHeaderComponent::notSortable);
    header.addColumn("GAIN dB", Gain, 66, 50, 90, juce::TableHeaderComponent::notSortable);
    header.addColumn("PEAK", Peak, 50, 40, 80, juce::TableHeaderComponent::notSortable);
    header.addColumn("MARGIN", Margin, 60, 50, 90, juce::TableHeaderComponent::notSortable);
    header.addColumn("WHY", Why, 230, 80, 700, juce::TableHeaderComponent::notSortable);
    header.setColour(juce::TableHeaderComponent::backgroundColourId, juce::Colour(0xff222224));
    header.setColour(juce::TableHeaderComponent::textColourId, fairy_juce::colours::silkscreen);
    header.setColour(juce::TableHeaderComponent::outlineColourId, juce::Colour(0xff3a3a3d));
    table.setRowHeight(26);
    table.setHeaderHeight(24);
    table.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);

    for (auto* l : { &status, &calibration, &listenLabel, &details })
    {
        l->setFont(RackLookAndFeel::silkscreenFont(10.0f));
        l->setColour(juce::Label::textColourId, fairy_juce::colours::silkscreen);
        l->setJustificationType(juce::Justification::centredLeft);
    }
    details.setFont(RackLookAndFeel::silkscreenFont(10.0f));
    details.setColour(juce::Label::textColourId, fairy_juce::colours::white);
    details.setJustificationType(juce::Justification::topLeft);
    details.setMinimumHorizontalScale(1.0f);

    setStrength(prepare.strength());
    setListen(Listen::Recording);
    rebuild();
    setSize(860, 520);
}

PreparePanel::~PreparePanel() = default;

void PreparePanel::setStrength(Strength s)
{
    prepare.setStrength(s);
    const auto mark = [&](juce::TextButton& b, bool on) {
        b.setColour(juce::TextButton::buttonColourId, on ? fairy_juce::colours::amber : juce::Colour(0xff3a3a3d));
        b.setColour(juce::TextButton::textColourOffId, on ? juce::Colours::black : fairy_juce::colours::white);
    };
    mark(gentle, s == Strength::Gentle);
    mark(normal, s == Strength::Normal);
    mark(strong, s == Strength::Strong);
}

void PreparePanel::setListen(Listen l)
{
    mode = l;
    const auto mark = [&](juce::TextButton& b, bool on) {
        b.setColour(juce::TextButton::buttonColourId, on ? fairy_juce::colours::amber : juce::Colour(0xff3a3a3d));
        b.setColour(juce::TextButton::textColourOffId, on ? juce::Colours::black : fairy_juce::colours::white);
    };
    mark(recording, l == Listen::Recording);
    mark(original, l == Listen::Original);
    mark(preparedButton, l == Listen::Prepared);
    if (onListen)
        onListen(l);
}

void PreparePanel::startAnalysis()
{
    std::vector<Analyzer::Item> items;
    const auto& p = project.project();
    for (const auto* list : { &p.sideA.tracks, &p.sideB.tracks, &p.unplaced })
        for (const auto& t : *list)
        {
            const auto e = prepare.evidenceFor(t.id);
            if (!e || isStale(*e, t))
                items.push_back({ t });
        }
    if (items.empty())
    {
        status.setText("Everything is analysed already.", juce::dontSendNotification);
        return;
    }
    analyzer.reset();
    const int token = prepare.beginAnalysis();
    status.setText("Analysing 0/" + juce::String(static_cast<int>(items.size())) + "...", juce::dontSendNotification);
    analyzer = std::make_unique<Analyzer>(*this, factory, token, std::move(items));
    rebuild();
}

void PreparePanel::cancelAnalysis()
{
    prepare.cancelAnalysis();
    analyzer.reset();
    status.setText("Analysis cancelled.", juce::dontSendNotification);
    rebuild();
}

void PreparePanel::analysed(int token, PreparationEvidence e, int done, int total)
{
    if (!prepare.deliver(token, std::move(e)))
        return; // cancelled or superseded
    status.setText("Analysing " + juce::String(done) + "/" + juce::String(total) + "...", juce::dontSendNotification);
    if (done >= total)
    {
        prepare.finishAnalysis(token);
        prepare.prepareAll(); // the one primary action: analysis ends with proposals on screen
        status.setText("Analysis done. Review the proposals, then Apply All.", juce::dontSendNotification);
    }
    rebuild();
}

void PreparePanel::applyAll()
{
    const auto r = prepare.applyAll();
    juce::String s = juce::String(r.applied) + " applied";
    if (r.keptUserEdits > 0)
        s << ", " << r.keptUserEdits << " of your own settings kept";
    if (r.skippedWarnings > 0)
        s << ", " << r.skippedWarnings << " with a warning left alone";
    status.setText(s + ".", juce::dontSendNotification);
}

void PreparePanel::refresh()
{
    rebuild();
}

void PreparePanel::rebuild()
{
    rows = prepare.statuses();
    blocks = prepare.playbackBlocks();
    calibration.setText(text(prepare.calibrationText()), juce::dontSendNotification);
    table.updateContent();
    table.repaint();
    cancelButton.setEnabled(prepare.analysing());
    analyzeButton.setEnabled(!prepare.analysing());
    bool anyProposal = false, anyDiff = false;
    for (const auto& r : rows)
    {
        anyProposal = anyProposal || r.hasProposal;
        anyDiff = anyDiff || (r.hasProposal && r.classification != PreparationClass::Warning && !r.userEdited && !r.accepted);
    }
    applyButton.setEnabled(anyProposal);
    updateDetails();
}

void PreparePanel::selectRow(int row)
{
    selected = row;
    updateDetails();
}

void PreparePanel::updateDetails()
{
    const bool valid = selected >= 0 && selected < static_cast<int>(rows.size());
    applyOneButton.setEnabled(valid && rows[static_cast<std::size_t>(selected)].hasProposal);
    clearButton.setEnabled(valid && rows[static_cast<std::size_t>(selected)].accepted);
    bool blocked = false;
    if (valid)
        for (const auto& b : blocks)
            blocked = blocked || b.id == rows[static_cast<std::size_t>(selected)].id;
    allowButton.setEnabled(valid);
    juce::String d;
    if (!valid)
    {
        d = "Select a track to see why it was classified as it was.";
        if (!blocks.empty())
            d << "\n" << juce::String(static_cast<int>(blocks.size())) << " track(s) block playback: select one to read why.";
    }
    else
    {
        const auto& r = rows[static_cast<std::size_t>(selected)];
        d << r.label << (r.userEdited ? "  (your settings)" : r.accepted ? "  (applied)" : "");
        for (const auto& why : r.reasons)
            d << "\n- " << text(why);
        for (const auto& b : blocks)
            if (b.id == r.id)
                d << "\nBLOCKS PLAYBACK: " << text(b.reason) << " Use Allow clipping to record that you accept it.";
    }
    details.setText(d, juce::dontSendNotification);
}

void PreparePanel::paint(juce::Graphics& g)
{
    g.fillAll(fairy_juce::colours::panel);
}

void PreparePanel::resized()
{
    auto area = getLocalBounds().reduced(14, 12);
    auto top = area.removeFromTop(28);
    analyzeButton.setBounds(top.removeFromLeft(80));
    top.removeFromLeft(4);
    cancelButton.setBounds(top.removeFromLeft(64));
    top.removeFromLeft(12);
    prepareButton.setBounds(top.removeFromLeft(96));
    top.removeFromLeft(6);
    gentle.setBounds(top.removeFromLeft(64));
    top.removeFromLeft(2);
    normal.setBounds(top.removeFromLeft(64));
    top.removeFromLeft(2);
    strong.setBounds(top.removeFromLeft(64));
    top.removeFromLeft(10);
    applyButton.setBounds(top.removeFromLeft(88));
    top.removeFromLeft(14);
    status.setBounds(top);

    area.removeFromTop(6);
    auto second = area.removeFromTop(26);
    calibration.setBounds(second.removeFromLeft(420));
    listenLabel.setBounds(second.removeFromLeft(44));
    recording.setBounds(second.removeFromLeft(84));
    second.removeFromLeft(2);
    original.setBounds(second.removeFromLeft(74));
    second.removeFromLeft(2);
    preparedButton.setBounds(second.removeFromLeft(74));

    area.removeFromTop(6);
    auto bottom = area.removeFromBottom(130);
    auto buttons = bottom.removeFromTop(28);
    applyOneButton.setBounds(buttons.removeFromLeft(64));
    buttons.removeFromLeft(4);
    clearButton.setBounds(buttons.removeFromLeft(64));
    buttons.removeFromLeft(4);
    allowButton.setBounds(buttons.removeFromLeft(124));
    details.setBounds(bottom.reduced(0, 4));
    table.setBounds(area);
}

void PreparePanel::paintRowBackground(juce::Graphics& g, int row, int w, int h, bool selectedRow)
{
    g.setColour(selectedRow ? juce::Colour(0x40e8a23a) : row % 2 == 0 ? juce::Colour(0x14ffffff) : juce::Colours::transparentBlack);
    g.fillRect(0, 0, w, h);
}

void PreparePanel::paintCell(juce::Graphics& g, int row, int column, int w, int h, bool)
{
    if (row < 0 || row >= static_cast<int>(rows.size()))
        return;
    const auto& r = rows[static_cast<std::size_t>(row)];
    const auto labelOf = [&](int index) {
        const auto& p = project.project();
        const auto find = [&](const std::vector<Track>& list, char letter) -> juce::String {
            for (std::size_t i = 0; i < list.size(); ++i)
                if (list[i].id == r.id)
                    return juce::String::charToString(static_cast<juce::juce_wchar>(letter)) + juce::String(static_cast<int>(i) + 1);
            return {};
        };
        (void) index;
        auto s = find(p.sideA.tracks, 'A');
        if (s.isEmpty()) s = find(p.sideB.tracks, 'B');
        if (s.isEmpty()) s = find(p.unplaced, 'U');
        return s;
    };
    const auto titleOf = [&]() -> juce::String {
        if (const auto* t = project.project().findTrack(r.id))
            return juce::String::fromUTF8(t->title.c_str());
        return {};
    };

    g.setFont(RackLookAndFeel::silkscreenFont(10.0f));
    g.setColour(fairy_juce::colours::white);
    auto bounds = juce::Rectangle<int>(0, 0, w, h).reduced(4, 0);
    const bool known = r.analysed && !r.stale;
    switch (column)
    {
        case Position: g.setColour(fairy_juce::colours::silkscreen); g.drawText(labelOf(row), bounds, juce::Justification::centredLeft, true); break;
        case Title: g.drawText(titleOf(), bounds, juce::Justification::centredLeft, true); break;
        case State:
            g.setColour(colourFor(r.classification, known));
            g.drawText(text(r.label) + (r.accepted ? " *" : ""), bounds, juce::Justification::centredLeft, false);
            break;
        case Lufs: g.drawText(known ? juce::String(formatLevel(r.lufs)) : "--", bounds, juce::Justification::centredRight, false); break;
        case Peak: g.drawText(known ? juce::String(formatLevel(r.predictedPeakDb)) : "--", bounds, juce::Justification::centredRight, false); break;
        case Margin:
            g.drawText(r.marginDb ? juce::String(formatGain(*r.marginDb)) : "--", bounds, juce::Justification::centredRight, false);
            break;
        case Why:
            g.setColour(fairy_juce::colours::silkscreen);
            g.setFont(RackLookAndFeel::silkscreenFont(8.0f));
            g.drawFittedText(r.reasons.empty() ? juce::String() : text(r.reasons.back() == "Ready: passes with no processing." || r.reasons.size() == 1 ? r.reasons.back() : r.reasons[1]),
                             bounds, juce::Justification::centredLeft, 2, 1.0f);
            break;
        default: break;
    }
}

void PreparePanel::cellClicked(int row, int, const juce::MouseEvent&)
{
    table.selectRow(row);
}

juce::Component* PreparePanel::refreshComponentForCell(int row, int column, bool, juce::Component* existing)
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
    label->setText(r.analysed ? juce::String(formatGain(r.gainDb)) : juce::String("--"), juce::dontSendNotification);
    label->setEnabled(r.analysed && !r.stale);
    const auto id = r.id;
    label->onValue = [this, id](const std::string& typed) {
        const auto value = parseGain(typed);
        if (!value)
            return rebuild();
        auto settings = project.project().findTrack(id) ? project.project().findTrack(id)->preparation.value_or(PreparationSettings{}) : PreparationSettings{};
        settings.gainDb = *value;
        if (!prepare.override_(id, settings))
            rebuild();
    };
    return label;
}
} // namespace reeltease::ui
