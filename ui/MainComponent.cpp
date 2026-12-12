#include "MainComponent.h"

#include <tuple>

#include <fairy_juce_ui/RackLookAndFeel.h>

#include "AnalysisCache.h"
#include "RoutingSettings.h"
#include "UiModel.h"

namespace reeltease::ui
{
namespace
{
using fairy_juce::RackLookAndFeel;
const std::vector<juce::String> kTapeTexts { "side A?", "keep this one", "check levels", "mix v3", "night drive",
                                             "do not tape over", "C90", "dub of dub", "final?", "A or B?" };

AnalysisCache& sharedCache()
{
    static AnalysisCache cache;
    return cache;
}
} // namespace

MainComponent::MainComponent(CassetteProject project)
    : controller(std::move(project)),
      sideA(controller, state, ListId::SideA, "SIDE A"),
      sideB(controller, state, ListId::SideB, "SIDE B"),
      unplaced(controller, state, ListId::Unplaced, "UNPLACED"),
      chooser(controller),
      cache(&sharedCache())
{
    setLookAndFeel(&lookAndFeel);
    juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel); // message boxes and menus are top-level windows
    setWantsKeyboardFocus(true);

    for (auto* w : { &background, &tape })
    {
        w->setSeed(11);
        w->setTapeTexts(kTapeTexts);
        w->setInterceptsMouseClicks(false, false);
    }
    addAndMakeVisible(background); // first: behind every control

    for (auto* c : std::initializer_list<juce::Component*> { &sideA, &sideB, &unplaced, &chooser, &addButton,
                                                             &exportButton, &audioButton, &levelsButton, &prepareButton, &calibrateButton, &undoButton, &redoButton, &transport })
        addAndMakeVisible(*c);
    addAndMakeVisible(tape); // last: paper strips over the controls, never takes the mouse

    addButton.onClick = [this] { addTracks(); };
    exportButton.onClick = [this] { exportPlaylists(); };
    audioButton.onClick = [this] { openAudioSettings(); };
    levelsButton.onClick = [this] { openLevels(); };
    prepareButton.onClick = [this] { openPrepare(); };
    calibrateButton.onClick = [this] { showCalibrationMenu(); };
    engine.setPeakProvider([this](const Track& t) -> std::optional<double> {
        const auto m = measurements.find(t.id.value);
        if (m != measurements.end() && m->second.valid)
            return std::optional<double>(m->second.samplePeakDb);
        const auto e = prepareController.evidenceFor(t.id);
        return e && e->valid ? std::optional<double>(e->samplePeakDb) : std::nullopt;
    });

    formats.registerBasicFormats();
    engine.setSourceFactory(std::shared_ptr<audio::TrackSourceFactory>(&trackSources, [](audio::TrackSourceFactory*) {}));
    transport.onPlay = [this](audio::SideId side) { play(side); };
    transport.onStop = [this] { stopPlayback(); };
    transport.onResetMeters = [this] { engine.resetMeters(); };
    transport.onPreviousTransition = [this] { stepTransition(-1); };
    transport.onNextTransition = [this] { stepTransition(+1); };
    transport.onPreviewTransition = [this] { stepTransition(0); };
    transport.onPreviewSideChanged = [this](audio::SideId) { navigator = audio::TransitionNavigator(); projectChanged(); };
    startTimerHz(10);
    undoButton.onClick = [this] { controller.undo(); };
    redoButton.onClick = [this] { controller.redo(); };
    state.selectionChanged = [this] {
        sideA.refresh();
        sideB.refresh();
        unplaced.refresh();
    };
    controller.addListener([this] { projectChanged(); });
    projectChanged();
    timerCallback(); // initial transport state before the first tick
    setSize(1000, 628);
}

namespace
{
juce::File routingFile()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Reel Tease")
        .getChildFile("audio-routing.json");
}
} // namespace

void MainComponent::openAudioSettings()
{
    if (audioDialog != nullptr)
    {
        audioDialog->toFront(true);
        return;
    }

    std::optional<audio::StoredRouting> saved;
    if (const auto file = routingFile(); file.existsAsFile())
        saved = audio::routingFromJson(file.loadFileAsString().toStdString());

    auto content = std::make_unique<AudioSettingsComponent>(deviceBackend, saved);
    content->onRoutingChanged = [this](const audio::StoredRouting& routing, bool valid) {
        routingReady = valid; // the dialog has already handed a valid routing to the backend
        if (!valid)
            return; // a routing that cannot be armed never replaces the stored one
        const auto file = routingFile();
        file.getParentDirectory().createDirectory();
        file.replaceWithText(juce::String(audio::routingToJson(routing)));
    };

    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Audio routing";
    options.dialogBackgroundColour = fairy_juce::colours::panel;
    options.content.setOwned(content.release());
    options.componentToCentreAround = this;
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = false;
    options.resizable = false;
    audioDialog = options.launchAsync();
}

void MainComponent::applyListen(PreparePanel::Listen listen)
{
    listenMode = listen;
    const auto& p = controller.project();
    const auto playing = engine.transport();
    if (playing.state != audio::EngineState::Playing || playing.mode != audio::TransportMode::Side)
        return;
    const auto& tracks = (playing.side == audio::SideId::A ? p.sideA : p.sideB).tracks;
    for (const auto& t : tracks)
    {
        if (!t.preparation)
            continue;
        audio::LoudnessMatch match = audio::recordingMatch();
        if (listen != PreparePanel::Listen::Recording)
        {
            const auto e = prepareController.evidenceFor(t.id);
            match = e ? audio::matchFromEvidence(e->lufs, *t.preparation) : audio::unavailableMatch("the track has not been analysed");
        }
        engine.setPreparation(t.id, *t.preparation, match);
    }
    engine.selectAudition(listen == PreparePanel::Listen::Original ? audio::AuditionPath::Original : audio::AuditionPath::Prepared);
}

juce::File MainComponent::dataFolder(const char* sub)
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Reel Tease").getChildFile(sub);
}

namespace
{
std::string today()
{
    return juce::Time::getCurrentTime().formatted("%Y-%m-%d").toStdString();
}
} // namespace

std::optional<calibration::MeasurementRecord> MainComponent::projectCalibration(presets::PresetSelection& current) const
{
    const auto& snaps = controller.project().presets;
    const auto found = snaps.find(calibration::kProjectSnapshotKey);
    if (found == snaps.end())
        return std::nullopt;
    const auto record = calibration::recordFromSnapshot(found->second);
    if (!record.ok)
        return std::nullopt;
    // the chain the project says it uses now; with no snapshots of its own, the one the measurement was made with
    current = record.record.selection;
    for (const auto* key : { "interface", "deck", "cassette" })
    {
        const auto it = snaps.find(key);
        if (it == snaps.end())
            continue;
        const auto parsed = juce::JSON::parse(juce::String::fromUTF8(it->second.c_str()));
        if (std::string(key) == "interface") { auto r = presets::interfaceFromVar(parsed); if (r.status == presets::ReadStatus::Ok) current.interface = r.preset; }
        else if (std::string(key) == "deck") { auto r = presets::deckFromVar(parsed); if (r.status == presets::ReadStatus::Ok) current.deck = r.preset; }
        else { auto r = presets::cassetteFromVar(parsed); if (r.status == presets::ReadStatus::Ok) current.cassette = r.preset; }
    }
    return record.record;
}

void MainComponent::refreshCalibration()
{
    presets::PresetSelection current;
    const auto record = projectCalibration(current);
    prepareController.setCalibration(record ? calibration::calibrationInput(*record, current, today()) : std::nullopt);
}

void MainComponent::keepCalibration(const calibration::MeasurementRecord& record)
{
    if (record.status != calibration::MeasurementStatus::Valid)
        return; // saved as history only: the project keeps the measurement it had
    auto snaps = controller.project().presets;
    const auto text = [](const juce::var& v) { return juce::JSON::toString(v, false).toStdString(); };
    if (record.selection.interface) snaps["interface"] = text(presets::toVar(*record.selection.interface));
    if (record.selection.deck) snaps["deck"] = text(presets::toVar(*record.selection.deck));
    if (record.selection.cassette) snaps["cassette"] = text(presets::toVar(*record.selection.cassette));
    snaps[calibration::kProjectSnapshotKey] = calibration::snapshotText(record);
    controller.setPresets(std::move(snaps));
    refreshCalibration();
    if (prepareView != nullptr)
        prepareView->refresh();
}

void MainComponent::openPresets()
{
    if (presetsDialog != nullptr)
    {
        presetsDialog->toFront(true);
        return;
    }
    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Presets";
    options.dialogBackgroundColour = fairy_juce::colours::panel;
    auto* editor = new PresetEditor(presetStore, today());
    editor->onUseInProject = [this](const std::string& id) {
        const auto deck = presetStore.deckById(id);
        if (!deck)
            return;
        auto snapshots = controller.project().presets;
        snapshots["deck"] = juce::JSON::toString(presets::toVar(*deck), true).toStdString();
        controller.setPresets(std::move(snapshots)); // listeners redraw the counters
    };
    editor->onChanged = [this] {
        projectChanged(); // a deck's counter readings may have changed
        if (auto* d = calibrateDialog.getComponent())
            if (auto* host = dynamic_cast<CalibrationHost*>(d->getContentComponent()))
                host->reloadPresets();
    };
    options.content.setOwned(editor);
    options.componentToCentreAround = this;
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = false;
    options.resizable = false;
    presetsDialog = options.launchAsync();
}

void MainComponent::showCalibrationMenu()
{
    juce::PopupMenu menu;
    menu.addItem(1, "Full calibration...");
    menu.addItem(2, "Quick check before a transfer...");
    menu.addSeparator();
    menu.addItem(3, "Presets...");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&calibrateButton), [this](int choice) {
        if (choice == 1) openCalibration(false);
        else if (choice == 2) openCalibration(true);
        else if (choice == 3) openPresets();
    });
}

void MainComponent::openCalibration(bool quick)
{
    if (calibrateDialog != nullptr)
    {
        calibrateDialog->toFront(true);
        return;
    }
    engine.stop(); // the calibration needs the device to itself

    std::optional<audio::StoredRouting> stored;
    if (const auto file = routingFile(); file.existsAsFile())
        stored = audio::routingFromJson(file.loadFileAsString().toStdString());
    if (!stored || !stored->returnInput)
    {
        showPlaybackMessage("Calibration needs the audio output and the return input: choose them in Audio first.");
        openAudioSettings();
        return;
    }
    CalibrationDevice device;
    calibration::RoutingPlan plan;
    bool found = false;
    for (const auto& d : deviceBackend.enumerateDevices())
    {
        if (d.backend != stored->output.backend || d.name != stored->output.deviceName)
            continue;
        const auto pair = audio::resolveMapping(d, stored->output);
        const auto& names = d.inputChannelNames;
        const auto l = std::find(names.begin(), names.end(), stored->returnInput->left);
        const auto r = std::find(names.begin(), names.end(), stored->returnInput->right);
        if (!pair || l == names.end() || r == names.end())
            break;
        device = {d.backend, d.name, pair->left, pair->right, static_cast<int>(l - names.begin()), static_cast<int>(r - names.begin()), stored->sampleRate};
        plan.outputDevice = plan.inputDevice = d.name;
        plan.outputChannels = { pair->left, pair->right };
        plan.inputChannels = { device.inLeft, device.inRight };
        found = true;
        break;
    }
    if (!found)
    {
        showPlaybackMessage("The chosen audio device or its channels are not available: check Audio.");
        openAudioSettings();
        return;
    }

    calibration::WizardOptions options;
    options.today = today();
    options.sampleRate = stored->sampleRate;
    options.asyncAnalysis = true;
    if (quick)
    {
        presets::PresetSelection current;
        auto reference = projectCalibration(current);
        if (!reference || reference->status != calibration::MeasurementStatus::Valid)
        {
            showPlaybackMessage("This project has no calibration yet: run a full calibration first.");
            return;
        }
        options.reference = std::move(reference);
        options.current = std::move(current);
    }
    const auto description = juce::String::fromUTF8(device.deviceName.c_str()) + ": outputs " + juce::String(device.outLeft + 1) + "-" +
                             juce::String(device.outRight + 1) + ", inputs " + juce::String(device.inLeft + 1) + "-" + juce::String(device.inRight + 1) +
                             " (change in Audio)";
    auto content = std::make_unique<CalibrationHost>(deviceManager, presetStore, measurementStore, options, device, plan, description);
    if (!content->startError.empty())
    {
        showPlaybackMessage("The audio device could not be opened for the calibration: " + juce::String::fromUTF8(content->startError.c_str()));
        return;
    }
    content->onKept = [this](const calibration::MeasurementRecord& r) { keepCalibration(r); };
    content->onClose = [this] { if (calibrateDialog != nullptr) calibrateDialog->exitModalState(0); };
    content->setEditPresets([this] { openPresets(); });
    content->setQuickLog(&sessionLog, controller.project().name);

    juce::DialogWindow::LaunchOptions launch;
    launch.dialogTitle = quick ? "Quick check" : "Calibrate";
    launch.dialogBackgroundColour = fairy_juce::colours::panel;
    launch.content.setOwned(content.release());
    launch.componentToCentreAround = this;
    launch.escapeKeyTriggersCloseButton = false; // an accidental Escape must not end a run
    launch.useNativeTitleBar = false;
    launch.resizable = false;
    calibrateDialog = launch.launchAsync();
}

void MainComponent::openPrepare()
{
    if (prepareDialog != nullptr)
    {
        prepareDialog->toFront(true);
        return;
    }
    refreshCalibration();
    auto content = std::make_unique<PreparePanel>(prepareController, controller, trackSources);
    prepareView = content.get();
    content->onListen = [this](PreparePanel::Listen l) { applyListen(l); };

    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Prepare for tape";
    options.dialogBackgroundColour = fairy_juce::colours::panel;
    options.content.setOwned(content.release());
    options.componentToCentreAround = this;
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = false;
    options.resizable = false;
    prepareDialog = options.launchAsync();
}

void MainComponent::openLevels()
{
    if (levelsDialog != nullptr)
    {
        levelsDialog->toFront(true);
        return;
    }
    auto content = std::make_unique<LevelsComponent>(controller, measurements, trackSources);
    levelsView = content.get();

    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Levels";
    options.dialogBackgroundColour = fairy_juce::colours::panel;
    options.content.setOwned(content.release());
    options.componentToCentreAround = this;
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = false;
    options.resizable = false;
    levelsDialog = options.launchAsync();
}

std::shared_ptr<const audio::PlaybackSnapshot> MainComponent::makeSnapshot() const
{
    auto snapshot = std::make_shared<audio::PlaybackSnapshot>();
    snapshot->sideA = controller.project().sideA;
    snapshot->sideB = controller.project().sideB;
    return snapshot;
}

void MainComponent::showPlaybackMessage(const juce::String& text)
{
    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Playback", text);
}

bool MainComponent::ensureRouting()
{
    if (routingReady)
        return true;

    const auto needSettings = [this](const juce::String& why) {
        showPlaybackMessage(why);
        openAudioSettings();
        return false;
    };

    const auto file = routingFile();
    std::optional<audio::StoredRouting> stored;
    if (file.existsAsFile())
        stored = audio::routingFromJson(file.loadFileAsString().toStdString());
    if (!stored)
        return needSettings("Choose the audio output first.");

    for (const auto& device : deviceBackend.enumerateDevices())
    {
        if (device.backend != stored->output.backend || device.name != stored->output.deviceName)
            continue;
        const auto pair = audio::resolveMapping(device, stored->output);
        if (!pair)
            break;

        audio::RoutingRequest request;
        request.output = *pair;
        request.sampleRate = stored->sampleRate;
        if (stored->returnInput)
        {
            const auto& names = device.inputChannelNames;
            const auto l = std::find(names.begin(), names.end(), stored->returnInput->left);
            const auto r = std::find(names.begin(), names.end(), stored->returnInput->right);
            if (l != names.end() && r != names.end())
                request.returnInput = audio::ChannelPair{static_cast<int>(l - names.begin()), static_cast<int>(r - names.begin())};
        }
        if (deviceBackend.select(device, request).ok())
        {
            routingReady = true;
            return true;
        }
        break;
    }
    return needSettings("The saved audio output is not available. Check the routing.");
}

void MainComponent::reportStart(audio::EngineResult result)
{
    using audio::EngineResult;
    switch (result)
    {
    case EngineResult::Ok: return;
    case EngineResult::EmptySide: showPlaybackMessage("This side has no tracks."); return;
    case EngineResult::NoSuchTransition: showPlaybackMessage("There is no transition to preview here."); return;
    case EngineResult::WouldClip:
    case EngineResult::PreflightFailed:
    {
        juce::String text = result == EngineResult::WouldClip ? "Playback is blocked: a gain would clip."
                                                              : "Playback did not start: a file cannot be played.";
        for (const auto& p : engine.preflightProblems())
            text << "\n- track " << (p.trackIndex + 1) << ": " << juce::String::fromUTF8(p.message.c_str()) << " ("
                 << juce::String::fromUTF8(p.path.c_str()) << ")";
        showPlaybackMessage(text);
        return;
    }
    case EngineResult::BackendFailed:
        routingReady = false;
        showPlaybackMessage("The audio device could not be opened. " + juce::String::fromUTF8(deviceBackend.lastError().c_str()));
        return;
    case EngineResult::WrongThread:
    case EngineResult::InvalidState:
    case EngineResult::NoSnapshot: showPlaybackMessage("Playback could not start."); return;
    }
}

void MainComponent::play(audio::SideId side)
{
    if (!ensureRouting())
        return;
    // An unresolved digital clip blocks playback until the user has recorded that they accept it (Prepare > Allow clipping).
    {
        juce::String blocked;
        const auto& tracks = (side == audio::SideId::A ? controller.project().sideA : controller.project().sideB).tracks;
        for (const auto& b : prepareController.playbackBlocks())
            for (std::size_t i = 0; i < tracks.size(); ++i)
                if (tracks[i].id == b.id)
                    blocked << "\n- track " << static_cast<int>(i) + 1 << ": " << juce::String::fromUTF8(b.reason.c_str());
        if (blocked.isNotEmpty())
            return showPlaybackMessage("Playback is blocked by a possible digital clip. Fix the level, or open Prepare and allow it:" + blocked);
    }
    engine.stop();
    engine.prepare(makeSnapshot());
    reportStart(engine.startSide(side));
    applyListen(listenMode);
    timerCallback();
}

void MainComponent::stopPlayback()
{
    engine.stop();
    timerCallback();
}

void MainComponent::startPreview(audio::SideId side, int transition)
{
    if (!ensureRouting())
        return;
    engine.stop();
    const auto snapshot = makeSnapshot();
    engine.prepare(snapshot);
    const auto& tracks = snapshot->side(side).tracks;
    if (transition < 0 || static_cast<std::size_t>(transition) + 1 >= tracks.size())
        return reportStart(audio::EngineResult::NoSuchTransition);
    reportStart(engine.startPreview(side, transition, tracks[static_cast<std::size_t>(transition)].transition.previewTail,
                                    tracks[static_cast<std::size_t>(transition) + 1].transition.previewIntro));
    timerCallback();
}

void MainComponent::stepTransition(int direction)
{
    const auto index = direction > 0 ? navigator.next() : direction < 0 ? navigator.previous()
                                                                          : (navigator.current() ? navigator.current() : navigator.next());
    if (index)
        startPreview(transport.previewSide(), *index);
}

void MainComponent::timerCallback()
{
    if (engine.transport().state == audio::EngineState::Finished)
        engine.stop(); // played to its end: release the device
    const auto& project = controller.project();
    const auto& side = transport.previewSide() == audio::SideId::A ? project.sideA : project.sideB;
    const auto count = audio::transitionCount(side);
    transport.setMeters(engine.meters());
    auto reading = transportReading(engine.transport(), deviceBackend.sampleRate(), count);
    {
        const auto t = engine.transport();
        const bool playing = t.state == audio::EngineState::Playing || t.state == audio::EngineState::Stopping || t.state == audio::EngineState::Finished;
        const auto& view = (playing ? t.side : transport.previewSide()) == audio::SideId::A ? counterA : counterB;
        if (view.state() == CounterView::State::Ready)
        {
            if (playing && t.mode == audio::TransportMode::Side && deviceBackend.sampleRate() > 0.0)
                reading.counter = "COUNTER " + view.text(Duration::fromSeconds(static_cast<double>(t.positionSamples) / deviceBackend.sampleRate()));
        }
        else
            reading.counter = view.note();
    }
    transport.setReading(reading, count, navigator.current());
}

MainComponent::~MainComponent()
{
    stopTimer();
    engine.stop();
    job.cancel();
    if (auto* dialog = audioDialog.getComponent())
        delete dialog; // its content refers to our device backend
    if (auto* dialog = levelsDialog.getComponent())
        delete dialog; // its content refers to the controller and the measurements
    if (auto* dialog = prepareDialog.getComponent())
        delete dialog; // its content refers to the controllers
    if (auto* dialog = calibrateDialog.getComponent())
        delete dialog; // stops the device before anything it calls goes away
    if (auto* dialog = presetsDialog.getComponent())
        delete dialog; // its content refers to the preset store
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

std::optional<presets::DeckPreset> MainComponent::currentDeck() const
{
    const auto& snaps = controller.project().presets;
    const auto found = snaps.find("deck");
    if (found == snaps.end())
        return std::nullopt;
    const auto read = presets::deckFromVar(juce::JSON::parse(juce::String::fromUTF8(found->second.c_str())));
    if (read.status != presets::ReadStatus::Ok)
        return std::nullopt;
    // the deck as it is in the library now, if it is still there: its counter may have been calibrated since
    if (const auto live = presetStore.deckById(read.preset.id))
        return *live;
    return read.preset;
}

void MainComponent::updateCounters()
{
    const auto deck = currentDeck();
    const auto& project = controller.project();
    counterA = CounterView::make(deck, project.sideA.capacity);
    counterB = CounterView::make(deck, project.sideB.capacity);
    sideA.setCounter(counterA);
    sideB.setCounter(counterB);
}

void MainComponent::projectChanged()
{
    updateCounters();
    sideA.refresh();
    sideB.refresh();
    unplaced.refresh();
    chooser.projectChanged();
    if (levelsView != nullptr)
        levelsView->refresh();
    if (prepareView != nullptr)
        prepareView->refresh();
    {
        // A gain changed while its side plays is heard at once, smoothed.
        const auto t = engine.transport();
        if (t.state == audio::EngineState::Playing && t.mode == audio::TransportMode::Side)
            for (const auto& track : (t.side == audio::SideId::A ? controller.project().sideA : controller.project().sideB).tracks)
                engine.setLiveGain(track.id, track.gainDb);
    }
    {
        const auto& side = transport.previewSide() == audio::SideId::A ? controller.project().sideA : controller.project().sideB;
        navigator.setCount(audio::transitionCount(side));
    }
    undoButton.setEnabled(controller.canUndo());
    redoButton.setEnabled(controller.canRedo());
}

void MainComponent::paintOverChildren(juce::Graphics& g)
{
    g.setFont(RackLookAndFeel::silkscreenFont(getWidth() < 900 ? 12.0f : 15.0f, 0.12f));
    g.setColour(fairy_juce::colours::white);
    g.drawText("REEL TEASE", getLocalBounds().removeFromTop(44).reduced(18, 0), juce::Justification::centredLeft, false);
    g.setFont(RackLookAndFeel::silkscreenFont(9.0f, 0.1f));
    g.setColour(fairy_juce::colours::silkscreen);
    if (getWidth() >= 900)
        g.drawText("FAIRY TAPES", getLocalBounds().removeFromTop(44).reduced(18, 0), juce::Justification::centredRight, false);
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced(14, 0);
    auto header = area.removeFromTop(44);
    if (getWidth() >= 900)
        header.removeFromRight(92); // room for the brand mark; narrower windows drop it to keep the buttons clear of the title
    const bool tight = getWidth() < 900; // narrow windows: slimmer buttons so none sits on the title
    const int btnGap = tight ? 4 : 6;
    const auto place = [&](juce::Component& c, int wide, int slim) {
        const int w = tight ? slim : wide;
        c.setBounds(header.removeFromRight(w).withSizeKeepingCentre(w, 24));
        header.removeFromRight(btnGap);
    };
    place(exportButton, 94, 80);
    place(redoButton, 60, 48);
    place(undoButton, 60, 48);
    place(addButton, 94, 82);
    place(audioButton, 54, 46);
    place(levelsButton, 58, 50);
    place(prepareButton, 66, 56);
    place(calibrateButton, 76, 64);

    area.removeFromBottom(10);
    const bool narrow = area.getWidth() < 760;
    auto bottom = area.removeFromBottom(narrow ? 120 : 130);
    area.removeFromBottom(8);
    transport.setBounds(area.removeFromBottom(104));
    area.removeFromBottom(2);
    chooser.setBounds(bottom.removeFromRight(narrow ? bottom.getWidth() / 2 : bottom.getWidth() / 2));
    bottom.removeFromRight(8);
    unplaced.setBounds(bottom);

    const int gap = 12;
    const int w = (area.getWidth() - gap) / 2;
    sideA.setBounds(area.removeFromLeft(w));
    area.removeFromLeft(gap);
    sideB.setBounds(area);

    background.setBounds(getLocalBounds());
    juce::Rectangle<int> headerArea = getLocalBounds().removeFromTop(44);
    tape.setBounds(getLocalBounds());
    std::vector<juce::Rectangle<int>> clear;
    for (auto* c : std::initializer_list<juce::Component*> { &sideA, &sideB, &unplaced, &chooser, &transport })
        clear.push_back(c->getBounds());
    clear.push_back(headerArea);
    background.setKeepClear(clear);
    tape.setKeepClear(clear);
}

bool MainComponent::keyPressed(const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    if (mods.isCommandDown() && key.getKeyCode() == 'z')
        return mods.isShiftDown() ? controller.redo() || true : controller.undo() || true;
    if (mods.isCommandDown() && key.getKeyCode() == 'y')
        return controller.redo() || true;
    return false;
}

void MainComponent::addTracks()
{
    fileChooser = std::make_unique<juce::FileChooser>("Add tracks", juce::File(), "*.wav;*.flac;*.mp3;*.ogg;*.aif;*.aiff");
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectMultipleItems,
                             [this](const juce::FileChooser& fc) {
                                 std::vector<juce::File> files;
                                 for (const auto& f : fc.getResults())
                                     files.push_back(f);
                                 importFiles(std::move(files));
                             });
}

void MainComponent::exportPlaylists()
{
    fileChooser = std::make_unique<juce::FileChooser>("Export M3U8 playlists to...", juce::File());
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                             [this](const juce::FileChooser& fc) {
                                 const auto dir = fc.getResult();
                                 if (dir == juce::File())
                                     return;
                                 const auto name = controller.project().name.empty() ? std::string("cassette")
                                                                                     : controller.project().name;
                                 ExportCounters counters;
                                 const auto& project = controller.project();
                                 for (const auto& [side, view, out] : { std::tuple{ &project.sideA, &counterA, &counters.sideA },
                                                                        std::tuple{ &project.sideB, &counterB, &counters.sideB } })
                                     for (const auto& start : trackStartTimes(*side))
                                         out->push_back(view->text(start)); // empty unless the deck's counter is calibrated
                                 const auto result = exportM3u8(project, dir, name, &counters);
                                 juce::String text;
                                 if (!result.ok)
                                     text = juce::String::fromUTF8(result.error.c_str());
                                 else
                                     text = juce::String(static_cast<int>(result.written.size())) + " playlist(s) written to " +
                                            dir.getFullPathName() + ".";
                                 for (const auto& w : result.warnings)
                                     text << "\n- " << juce::String::fromUTF8(w.c_str());
                                 juce::AlertWindow::showMessageBoxAsync(result.ok ? juce::MessageBoxIconType::InfoIcon
                                                                                  : juce::MessageBoxIconType::WarningIcon,
                                                                        "Export M3U8", text);
                             });
}

void MainComponent::importFiles(std::vector<juce::File> files)
{
    if (files.empty())
        return;
    job.start(
        std::move(files),
        [safe = juce::Component::SafePointer<MainComponent>(this)](InspectionResult result) {
            juce::MessageManager::callAsync([safe, result = std::move(result)] {
                if (safe == nullptr)
                    return;
                for (const auto& f : result.files)
                {
                    if (f.status != InspectionStatus::Ok || !f.info)
                        continue;
                    Track t;
                    t.path = f.info->file.getFullPathName().toStdString();
                    t.title = f.info->title;
                    t.artist = f.info->artist;
                    t.duration = f.info->duration;
                    t.fileSizeBytes = f.info->key.sizeBytes;
                    t.fileModifiedMillis = f.info->key.modifiedMillis;
                    safe->controller.addTrack(std::move(t));
                }
            });
        },
        cache);
}
} // namespace reeltease::ui
