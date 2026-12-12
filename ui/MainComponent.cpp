#include "MainComponent.h"

#include <fairy_juce_ui/RackLookAndFeel.h>

#include "AnalysisCache.h"
#include "RoutingSettings.h"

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
                                                             &exportButton, &audioButton, &undoButton, &redoButton })
        addAndMakeVisible(*c);
    addAndMakeVisible(tape); // last: paper strips over the controls, never takes the mouse

    addButton.onClick = [this] { addTracks(); };
    exportButton.onClick = [this] { exportPlaylists(); };
    audioButton.onClick = [this] { openAudioSettings(); };
    undoButton.onClick = [this] { controller.undo(); };
    redoButton.onClick = [this] { controller.redo(); };
    state.selectionChanged = [this] {
        sideA.refresh();
        sideB.refresh();
        unplaced.refresh();
    };
    controller.addListener([this] { projectChanged(); });
    projectChanged();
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
    content->onRoutingChanged = [](const audio::StoredRouting& routing, bool valid) {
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

MainComponent::~MainComponent()
{
    job.cancel();
    if (auto* dialog = audioDialog.getComponent())
        delete dialog; // its content refers to our device backend
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void MainComponent::projectChanged()
{
    sideA.refresh();
    sideB.refresh();
    unplaced.refresh();
    chooser.projectChanged();
    undoButton.setEnabled(controller.canUndo());
    redoButton.setEnabled(controller.canRedo());
}

void MainComponent::paintOverChildren(juce::Graphics& g)
{
    g.setFont(RackLookAndFeel::silkscreenFont(15.0f, 0.12f));
    g.setColour(fairy_juce::colours::white);
    g.drawText("REEL TEASE", getLocalBounds().removeFromTop(44).reduced(18, 0), juce::Justification::centredLeft, false);
    g.setFont(RackLookAndFeel::silkscreenFont(9.0f, 0.1f));
    g.setColour(fairy_juce::colours::silkscreen);
    g.drawText("FAIRY TAPES", getLocalBounds().removeFromTop(44).reduced(18, 0), juce::Justification::centredRight, false);
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced(14, 0);
    auto header = area.removeFromTop(44);
    header.removeFromRight(110);
    exportButton.setBounds(header.removeFromRight(100).withSizeKeepingCentre(100, 24));
    header.removeFromRight(6);
    redoButton.setBounds(header.removeFromRight(60).withSizeKeepingCentre(60, 24));
    header.removeFromRight(6);
    undoButton.setBounds(header.removeFromRight(60).withSizeKeepingCentre(60, 24));
    header.removeFromRight(6);
    addButton.setBounds(header.removeFromRight(100).withSizeKeepingCentre(100, 24));
    header.removeFromRight(6);
    audioButton.setBounds(header.removeFromRight(64).withSizeKeepingCentre(64, 24));

    area.removeFromBottom(10);
    const bool narrow = area.getWidth() < 760;
    auto bottom = area.removeFromBottom(narrow ? 120 : 130);
    area.removeFromBottom(8);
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
    for (auto* c : std::initializer_list<juce::Component*> { &sideA, &sideB, &unplaced, &chooser })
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
                                 const auto result = exportM3u8(controller.project(), dir, name);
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
