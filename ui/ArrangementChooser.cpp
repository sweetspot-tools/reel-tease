#include "ArrangementChooser.h"

#include <fairy_juce_ui/RackLookAndFeel.h>

namespace reeltease::ui
{
namespace
{
using fairy_juce::RackLookAndFeel;
constexpr int kTitleOverhang = 10;
const char* const kStrategyNames[4] = { "Order", "Balance", "Fill A", "Free" };
const Strategy kStrategies[4] = { Strategy::PreserveOrder, Strategy::Balanced, Strategy::FillSideAFirst,
                                  Strategy::FreeOrder };
} // namespace

ArrangementChooser::ArrangementChooser(ProjectController& c) : juce::Thread("arrangement"), controller(c)
{
    for (int i = 0; i < 4; ++i)
    {
        auto& b = strategyButtons[i];
        b.setButtonText(kStrategyNames[i]);
        b.setClickingTogglesState(true);
        b.setRadioGroupId(101);
        b.setToggleState(i == 0, juce::dontSendNotification);
        b.onClick = [this, i] { strategy = i; };
        addAndMakeVisible(b);
    }
    suggestButton.onClick = [this] { suggest(); };
    addAndMakeVisible(suggestButton);

    for (int i = 0; i < 3; ++i)
    {
        auto& b = candidateButtons[i];
        b.setButtonText(juce::String(i + 1));
        b.setClickingTogglesState(true);
        b.setRadioGroupId(102);
        b.onClick = [this, i] {
            selected = i;
            updateButtons();
            repaint();
        };
        addChildComponent(b);
    }
    applyButton.onClick = [this] {
        if (selected >= 0 && selected < static_cast<int>(candidates.size()))
            controller.applyArrangement(candidates[static_cast<std::size_t>(selected)]); // listeners call projectChanged
    };
    addChildComponent(applyButton);
    updateButtons();
}

ArrangementChooser::~ArrangementChooser()
{
    generation = -1;
    stopThread(15000); // the search is bounded, so this is short
}

juce::Rectangle<int> ArrangementChooser::boxBounds() const
{
    return getLocalBounds().withTrimmedBottom(kTitleOverhang);
}

void ArrangementChooser::resized()
{
    auto box = boxBounds().reduced(12, 10);
    auto row1 = box.removeFromTop(24);
    suggestButton.setBounds(row1.removeFromRight(86));
    row1.removeFromRight(8);
    const int w = juce::jmin(78, row1.getWidth() / 4 - 4);
    for (auto& b : strategyButtons)
    {
        b.setBounds(row1.removeFromLeft(w));
        row1.removeFromLeft(4);
    }
    box.removeFromTop(8);
    auto row2 = box.removeFromTop(24);
    applyButton.setBounds(row2.removeFromRight(86));
    for (auto& b : candidateButtons)
    {
        b.setBounds(row2.removeFromLeft(34));
        row2.removeFromLeft(4);
    }
}

void ArrangementChooser::updateButtons()
{
    for (int i = 0; i < 3; ++i)
    {
        candidateButtons[i].setVisible(i < static_cast<int>(candidates.size()));
        candidateButtons[i].setToggleState(i == selected, juce::dontSendNotification);
    }
    applyButton.setVisible(!candidates.empty());
    applyButton.setEnabled(selected >= 0);
    suggestButton.setEnabled(!busy);
}

void ArrangementChooser::projectChanged()
{
    ++generation; // a search still running belongs to a project that no longer exists
    candidates.clear();
    selected = -1;
    busy = false;
    message = {};
    updateButtons();
    repaint();
}

void ArrangementChooser::suggest()
{
    if (busy)
        return;
    pending = requestFromProject(controller.project(), kStrategies[strategy]);
    if (pending.tracks.empty())
    {
        message = "NO TRACKS YET";
        repaint();
        return;
    }
    stopThread(15000);
    candidates.clear();
    selected = -1;
    busy = true;
    message = "SEARCHING…";
    updateButtons();
    repaint();
    startThread();
}

void ArrangementChooser::run()
{
    const auto gen = generation.load();
    auto result = arrange(pending);
    juce::MessageManager::callAsync([safe = juce::Component::SafePointer<ArrangementChooser>(this), result, gen] {
        if (safe != nullptr)
            safe->showResult(result, gen);
    });
}

void ArrangementChooser::showResult(std::vector<ArrangementCandidate> result, int gen)
{
    if (gen != generation.load())
        return;
    busy = false;
    candidates = std::move(result);
    selected = candidates.empty() ? -1 : 0;
    message = candidates.empty() ? "NO ARRANGEMENT" : juce::String();
    updateButtons();
    repaint();
}

void ArrangementChooser::paint(juce::Graphics& g)
{
    RackLookAndFeel::drawBoxWithTitle(g, boxBounds(), "ARRANGE", RackLookAndFeel::TitleSide::bottom);
    auto box = boxBounds().reduced(14, 10);
    box.removeFromTop(24 + 8 + 24 + 6);
    g.setFont(RackLookAndFeel::silkscreenFont(10.0f));
    if (selected >= 0 && selected < static_cast<int>(candidates.size()))
    {
        const auto& c = candidates[static_cast<std::size_t>(selected)];
        g.setColour(fairy_juce::colours::white);
        g.drawFittedText(juce::String::fromUTF8(c.explanation.c_str()), box, juce::Justification::topLeft, 3, 1.0f);
        if (!c.exhaustive)
        {
            g.setColour(fairy_juce::colours::amber);
            g.drawText("BEST FOUND, NOT PROVEN OPTIMAL", box.removeFromBottom(12), juce::Justification::bottomLeft, false);
        }
    }
    else
    {
        g.setColour(fairy_juce::colours::silkscreen);
        g.drawFittedText(message.isEmpty() ? juce::String("Pick a strategy and press Suggest. Nothing changes until Apply.")
                                           : message,
                         box, juce::Justification::topLeft, 3, 1.0f);
    }
}
} // namespace reeltease::ui
