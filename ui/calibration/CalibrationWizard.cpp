#include "CalibrationWizard.h"

#include <fairy_juce_ui/RackLookAndFeel.h>

namespace reeltease::ui
{
using fairy_juce::RackLookAndFeel;
using namespace calibration;

namespace
{
juce::String text(const std::string& s) { return juce::String::fromUTF8(s.c_str()); }

juce::String fmt(double v, int digits = 1) { return juce::String(v, digits); }

const char* const kStepNames[] = { "EQUIPMENT", "ROUTING", "INTERFACE", "DECK", "ALIGN", "MEASURE", "RESULT" };

int chipFor(WizardStep s)
{
    switch (s)
    {
        case WizardStep::Presets: return 0;
        case WizardStep::Routing: return 1;
        case WizardStep::InterfaceCheck: return 2;
        case WizardStep::ConnectDeck: return 3;
        case WizardStep::Alignment: return 4;
        case WizardStep::Measure:
        case WizardStep::TapeRewind:
        case WizardStep::TapePlayback:
        case WizardStep::Analysing: return 5;
        case WizardStep::Result:
        case WizardStep::Done:
        case WizardStep::Failed:
        case WizardStep::Cancelled: return 6;
    }
    return 0;
}

juce::String channelBlock(const char* name, const ChannelMeasurement& c, double testedMax)
{
    juce::String s;
    s << name << "\n";
    s << "  Level through the chain  " << fmt(c.gainDb) << " dB\n";
    s << "  Noise floor              " << fmt(c.noiseDbfs, 0) << " dBFS (" << fmt(c.snrDb, 0) << " dB under the tone)\n";
    s << "  Distortion               " << fmt(c.thdPercent, 2) << " %\n";
    s << "  Saturation               " << (c.saturationLevelDbfs ? "from " + fmt(*c.saturationLevelDbfs) + " dBFS"
                                                                : "none up to " + fmt(testedMax) + " dBFS") << "\n";
    s << "  Clean up to              " << fmt(c.highestCleanDbfs) << " dBFS\n";
    if (c.inverted) s << "  Polarity                 inverted\n";
    return s;
}
} // namespace

CalibrationWizard::CalibrationWizard(CalibrationWizardController& c, presets::PresetStore& p, MeasurementStore& s)
    : controller(c), presets(p), store(s)
{
    for (auto* x : std::initializer_list<juce::Component*> { &title, &stepLine, &body, &message, &routingText, &results, &progressText, &interfaceBox,
                                                              &deckBox, &cassetteBox, &monitoring, &editPresets, &back, &cancel, &primary, &secondary, &tertiary, &bar })
        addAndMakeVisible(*x);

    title.setFont(RackLookAndFeel::silkscreenFont(15.0f));
    title.setColour(juce::Label::textColourId, fairy_juce::colours::amber);
    for (auto* l : { &stepLine, &progressText })
    {
        l->setFont(RackLookAndFeel::silkscreenFont(9.0f));
        l->setColour(juce::Label::textColourId, fairy_juce::colours::silkscreen);
    }
    for (auto* l : { &body, &message, &routingText, &results })
    {
        l->setFont(RackLookAndFeel::silkscreenFont(11.0f));
        l->setColour(juce::Label::textColourId, fairy_juce::colours::white);
        l->setJustificationType(juce::Justification::topLeft);
        l->setMinimumHorizontalScale(1.0f);
    }
    message.setColour(juce::Label::textColourId, fairy_juce::colours::amber);
    results.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::plain)));

    reloadPresets();
    editPresets.onClick = [this] { if (onEditPresets) onEditPresets(); };
    for (auto* b : { &interfaceBox, &deckBox, &cassetteBox })
        b->onChange = [this] { applyChoices(); };
    monitoring.onClick = [this] { applyChoices(); };

    back.onClick = [this] { controller.back(); refresh(); };
    cancel.onClick = [this] {
        if (controller.step() == WizardStep::Failed || controller.step() == WizardStep::Cancelled || controller.step() == WizardStep::Done)
        {
            if (onClose) onClose();
            return;
        }
        controller.cancel();
        refresh();
    };
    primary.onClick = [this] { primaryClicked(); };
    secondary.onClick = [this] {
        const auto step = controller.step();
        if (step == WizardStep::Alignment)
        {
            if (secondary.getButtonText() == "Play tone") controller.playAlignmentTone();
            else controller.confirmZeroVu();
        }
        else if (step == WizardStep::Result && controller.quickResult())
        {
            calibration::SessionLog none{juce::File()};
            controller.proceedAnyway(quickLog != nullptr ? *quickLog : none, projectName);
        }
        else if (step == WizardStep::Result)
            controller.discard();
        refresh();
    };
    tertiary.onClick = [this] {
        if (controller.step() == WizardStep::Alignment)
            controller.skipAlignment();
        refresh();
    };
    setSize(660, 540);
    applyChoices(); // monitoring is treated as on until the user says otherwise
    refresh();
    startTimerHz(30);
}

CalibrationWizard::~CalibrationWizard() { stopTimer(); }

void CalibrationWizard::reloadPresets()
{
    const auto keep = [](juce::ComboBox& b, const auto& v) { return b.getSelectedId() > 0 && b.getSelectedId() <= static_cast<int>(v.size()) ? v[static_cast<std::size_t>(b.getSelectedId() - 1)].id : std::string(); };
    const auto kI = keep(interfaceBox, interfaces), kD = keep(deckBox, decks), kC = keep(cassetteBox, cassettes);
    presets.reload();
    interfaces = presets.interfaces();
    decks = presets.decks();
    cassettes = presets.cassettes();
    const auto fill = [](juce::ComboBox& b, const auto& v, const std::string& keepId) {
        b.clear(juce::dontSendNotification);
        int select = 0;
        for (std::size_t i = 0; i < v.size(); ++i)
        {
            b.addItem(text(v[i].name), static_cast<int>(i) + 1);
            if (v[i].id == keepId) select = static_cast<int>(i) + 1;
        }
        if (select > 0) b.setSelectedId(select, juce::dontSendNotification);
    };
    fill(interfaceBox, interfaces, kI);
    fill(deckBox, decks, kD);
    fill(cassetteBox, cassettes, kC);
    if (isShowing() || getWidth() > 0) applyChoices();
}

void CalibrationWizard::chooseDefaults()
{
    interfaceBox.setSelectedId(1, juce::dontSendNotification);
    deckBox.setSelectedId(1, juce::dontSendNotification);
    cassetteBox.setSelectedId(1, juce::dontSendNotification);
    applyChoices();
}

void CalibrationWizard::setRoutingPlan(RoutingPlan p, const juce::String& description)
{
    plan = std::move(p);
    routingDescription = description;
    applyChoices();
    refresh();
}

void CalibrationWizard::applyChoices()
{
    presets::PresetSelection s;
    const auto pick = [](int id, auto& v) { return id > 0 && id <= static_cast<int>(v.size()) ? std::optional(v[static_cast<std::size_t>(id - 1)]) : std::nullopt; };
    s.interface = pick(interfaceBox.getSelectedId(), interfaces);
    s.deck = pick(deckBox.getSelectedId(), decks);
    s.cassette = pick(cassetteBox.getSelectedId(), cassettes);
    controller.setSelection(s);
    plan.inputMonitoringEnabled = !monitoring.getToggleState(); // the user must say it is off; anything else counts as on
    controller.setRouting(plan);
}

void CalibrationWizard::primaryClicked()
{
    const auto step = controller.step();
    const auto instr = controller.instruction();
    switch (step)
    {
        case WizardStep::Presets:
        case WizardStep::Routing:
        case WizardStep::ConnectDeck:
        case WizardStep::TapeRewind:
        case WizardStep::Alignment:
            controller.next();
            break;
        case WizardStep::InterfaceCheck:
            controller.confirmStart();
            break;
        case WizardStep::Measure:
            if (instr.needsStrongerConfirmation) controller.confirmStronger(); else controller.confirmStart();
            break;
        case WizardStep::TapePlayback:
            if (instr.emitting) controller.finishCapture(); else controller.confirmStart();
            break;
        case WizardStep::Result:
        {
            if (controller.quickResult())
            {
                calibration::SessionLog none{juce::File()};
                controller.finishQuick(quickLog != nullptr ? *quickLog : none, projectName);
                break;
            }
            if (controller.accept(store) && onKept && controller.record())
                onKept(*controller.record());
            break;
        }
        case WizardStep::Failed:
        case WizardStep::Cancelled:
        case WizardStep::Done:
            if (onClose) onClose();
            break;
        case WizardStep::Analysing:
            break;
    }
    refresh();
}

void CalibrationWizard::timerCallback()
{
    controller.poll();
    refresh();
}

void CalibrationWizard::fillResults()
{
    juce::String t;
    if (const auto& q = controller.quickResult())
    {
        for (const auto& i : q->items)
        {
            t << juce::String(calibration::toString(i.status)).paddedRight(' ', 13) << text(i.label) << ": " << text(i.evidence) << "\n";
            if (!i.action.empty() && i.status != CheckStatus::Pass) t << "              -> " << text(i.action) << "\n";
        }
        results.setText(t, juce::dontSendNotification);
        return;
    }
    const auto& rec = controller.record();
    if (rec && rec->status == MeasurementStatus::Valid)
    {
        t << channelBlock("LEFT", rec->left, rec->testedMaxDbfs) << "\n" << channelBlock("RIGHT", rec->right, rec->testedMaxDbfs);
        if (const auto& r = controller.recommendation())
        {
            t << "\n" << text(r->summary) << "\n";
            for (const auto& w : r->warnings) t << "! " << text(w) << "\n";
            t << text(r->absoluteLevelNote) << "\n";
        }
    }
    else if (rec)
        t << text(rec->message) << "\nNothing was changed. This measurement is not used for recommendations.";
    results.setText(t, juce::dontSendNotification);
}

void CalibrationWizard::refresh()
{
    const auto step = controller.step();
    const auto instr = controller.instruction();
    title.setText(text(instr.title), juce::dontSendNotification);

    juce::String chips;
    const int current = chipFor(step);
    for (int i = 0; i < 7; ++i)
        chips << (i == current ? "[ " : "") << kStepNames[i] << (i == current ? " ]" : "") << "   ";
    stepLine.setText(chips, juce::dontSendNotification);

    body.setText(text(instr.text), juce::dontSendNotification);
    message.setText(text(controller.message()), juce::dontSendNotification);
    routingText.setText(routingDescription, juce::dontSendNotification);

    const bool presetsStep = step == WizardStep::Presets, routingStep = step == WizardStep::Routing;
    for (auto* b : { &interfaceBox, &deckBox, &cassetteBox })
        b->setVisible(presetsStep);
    editPresets.setVisible(presetsStep);
    routingText.setVisible(routingStep);
    monitoring.setVisible(routingStep);

    const bool runStep = step == WizardStep::InterfaceCheck || step == WizardStep::Measure || step == WizardStep::TapePlayback;
    bar.setVisible(runStep && instr.emitting);
    progressText.setVisible(runStep && instr.emitting);
    progressValue = controller.progress();
    if (const auto label = controller.currentSegmentLabel())
        progressText.setText(text(*label), juce::dontSendNotification);
    results.setVisible(step == WizardStep::Result);
    if (step == WizardStep::Result)
        fillResults();

    back.setVisible(instr.canBack);
    cancel.setVisible(instr.canCancel || step == WizardStep::Failed || step == WizardStep::Cancelled || step == WizardStep::Done);
    cancel.setButtonText(step == WizardStep::Failed || step == WizardStep::Cancelled || step == WizardStep::Done ? "Close" : "Cancel");

    juce::String label = text(instr.nextLabel);
    if (step == WizardStep::Failed || step == WizardStep::Cancelled || step == WizardStep::Done) label = {};
    primary.setButtonText(label);
    primary.setVisible(label.isNotEmpty());
    primary.setEnabled(step != WizardStep::Analysing);

    secondary.setVisible(false);
    tertiary.setVisible(false);
    if (step == WizardStep::Alignment)
    {
        const bool emitting = instr.emitting;
        secondary.setVisible(true);
        secondary.setButtonText(emitting ? "My deck reads 0 VU" : "Play tone");
        tertiary.setVisible(!emitting);
        tertiary.setButtonText("Skip");
    }
    else if (step == WizardStep::Result)
    {
        const auto& q = controller.quickResult();
        secondary.setVisible(!q || !q->passed());
        secondary.setButtonText(q ? "Proceed anyway" : "Discard");
    }
    repaint();
}

void CalibrationWizard::resized()
{
    auto area = getLocalBounds().reduced(18, 14);
    title.setBounds(area.removeFromTop(26));
    stepLine.setBounds(area.removeFromTop(16));
    area.removeFromTop(8);
    auto footer = area.removeFromBottom(30);
    area.removeFromBottom(6);
    message.setBounds(area.removeFromBottom(34));
    body.setBounds(area.removeFromTop(78));
    area.removeFromTop(6);
    results.setBounds(area); // the result step uses the whole space: the choice rows below are hidden then
    auto row = [&](juce::Component& c) { c.setBounds(area.removeFromTop(26)); area.removeFromTop(6); };
    row(interfaceBox);
    row(deckBox);
    row(cassetteBox);
    editPresets.setBounds(area.removeFromTop(26).removeFromLeft(140));
    routingText.setBounds(area.removeFromTop(40));
    monitoring.setBounds(area.removeFromTop(26));
    progressText.setBounds(area.removeFromTop(16));
    bar.setBounds(area.removeFromTop(14));

    cancel.setBounds(footer.removeFromLeft(90));
    footer.removeFromLeft(6);
    back.setBounds(footer.removeFromLeft(80));
    primary.setBounds(footer.removeFromRight(180));
    footer.removeFromRight(6);
    secondary.setBounds(footer.removeFromRight(160));
    footer.removeFromRight(6);
    tertiary.setBounds(footer.removeFromRight(80));
}

void CalibrationWizard::paint(juce::Graphics& g)
{
    g.fillAll(fairy_juce::colours::panel);
    g.setColour(juce::Colour(0xff3a3a3d));
    g.drawRect(getLocalBounds(), 1);
}
} // namespace reeltease::ui
