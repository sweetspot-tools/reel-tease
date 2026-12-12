#include "SideListComponent.h"

#include <fairy_juce_ui/RackLookAndFeel.h>

#include "UiModel.h"

namespace reeltease::ui
{
namespace
{
using fairy_juce::RackLookAndFeel;
constexpr int kRowHeight = 36;
constexpr int kTitleOverhang = 10; // the box title straddles the bottom border
} // namespace

// A ListBox that offers the Alt+arrow moves to the list before its own arrow handling gets them.
class SideListComponent::KeyedListBox : public juce::ListBox
{
public:
    using juce::ListBox::ListBox;
    std::function<bool(const juce::KeyPress&)> onKey;
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (onKey && onKey(key))
            return true;
        return juce::ListBox::keyPressed(key);
    }
};

SideListComponent::SideListComponent(ProjectController& c, UiState& s, ListId id, juce::String boxTitle)
    : controller(c), state(s), list(id), title(std::move(boxTitle))
{
    listBox = std::make_unique<KeyedListBox>("tracks", this);
    listBox->setRowHeight(kRowHeight);
    listBox->setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    listBox->setColour(juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    listBox->setOutlineThickness(0);
    listBox->onKey = [this](const juce::KeyPress& k) { return handleKey(k); };
    addAndMakeVisible(*listBox);

    if (list == ListId::Unplaced)
    {
        summary.setFont(RackLookAndFeel::silkscreenFont(9.0f, 0.08f));
        summary.setColour(juce::Label::textColourId, fairy_juce::colours::silkscreen);
        summary.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(summary);
    }
    else
        addAndMakeVisible(capacity);
    refresh();
}

SideListComponent::~SideListComponent() = default;

const std::vector<Track>& SideListComponent::tracks() const
{
    const auto& p = controller.project();
    switch (list)
    {
        case ListId::SideA: return p.sideA.tracks;
        case ListId::SideB: return p.sideB.tracks;
        case ListId::Unplaced: return p.unplaced;
    }
    return p.unplaced;
}

juce::Rectangle<int> SideListComponent::boxBounds() const
{
    return getLocalBounds().withTrimmedBottom(kTitleOverhang);
}

void SideListComponent::resized()
{
    auto box = boxBounds().reduced(10, 8);
    auto top = box.removeFromTop(26);
    if (list == ListId::Unplaced)
        summary.setBounds(top);
    else
        capacity.setBounds(top);
    listBox->setBounds(box.withTrimmedBottom(4));
}

int SideListComponent::getNumRows()
{
    return static_cast<int>(tracks().size());
}

int SideListComponent::rowOfSelection() const
{
    if (!state.selected)
        return -1;
    const auto& t = tracks();
    for (std::size_t i = 0; i < t.size(); ++i)
        if (t[i].id == *state.selected)
            return static_cast<int>(i);
    return -1;
}

bool SideListComponent::containsSelection() const
{
    return rowOfSelection() >= 0;
}

void SideListComponent::focusList()
{
    listBox->grabKeyboardFocus();
}

bool SideListComponent::listHasFocus() const
{
    return listBox->hasKeyboardFocus(true);
}

void SideListComponent::refresh()
{
    const auto& p = controller.project();
    if (list == ListId::SideA)
        capacity.setValues(sideDuration(p.sideA), p.sideA.capacity);
    else if (list == ListId::SideB)
        capacity.setValues(sideDuration(p.sideB), p.sideB.capacity);
    else
    {
        Duration total;
        for (const auto& t : p.unplaced)
            total += t.duration;
        const auto n = p.unplaced.size();
        summary.setText(juce::String(static_cast<int>(n)) + (n == 1 ? " TRACK" : " TRACKS") + "  ·  " + formatClock(total),
                        juce::dontSendNotification);
    }

    syncing = true;
    listBox->updateContent();
    const auto row = rowOfSelection();
    if (row >= 0)
    {
        listBox->selectRow(row, true, true);
        listBox->scrollToEnsureRowIsOnscreen(row);
    }
    else
        listBox->deselectAllRows();
    // Rows are components: make them take the new data.
    for (int i = 0; i < listBox->getNumRowsOnScreen() + 2; ++i)
        if (auto* r = dynamic_cast<TrackRowComponent*>(listBox->getComponentForRowNumber(i)))
            refreshComponentForRow(i, i == row, r);
    syncing = false;
    repaint();
}

juce::Component* SideListComponent::refreshComponentForRow(int row, bool, juce::Component* existing)
{
    const auto& t = tracks();
    if (row < 0 || row >= static_cast<int>(t.size()))
    {
        delete existing;
        return nullptr;
    }
    auto* r = dynamic_cast<TrackRowComponent*>(existing);
    if (r == nullptr)
    {
        delete existing;
        r = new TrackRowComponent();
        r->onSelect = [this](TrackId id) {
            state.select(id);
            listBox->grabKeyboardFocus();
        };
        r->onPauseEdited = [this](TrackId id, const juce::String& text) {
            if (const auto pause = parsePause(text.toStdString()))
                controller.setPause(id, *pause); // listeners redraw
            else
                refresh(); // not a pause: show the old value again
        };
    }
    const auto& track = t[static_cast<std::size_t>(row)];
    TrackRowComponent::Data d;
    d.id = track.id;
    d.list = list;
    d.index = row;
    d.title = juce::String::fromUTF8(track.title.c_str());
    d.artist = juce::String::fromUTF8(track.artist.c_str());
    d.duration = formatClock(track.duration);
    d.pause = formatPause(track.transition.pause);
    if (list != ListId::Unplaced)
    {
        const auto& project = controller.project();
        const auto starts = trackStartTimes(list == ListId::SideA ? project.sideA : project.sideB);
        d.counter = juce::String(counterView.text(starts[static_cast<std::size_t>(row)]));
    }
    d.selected = state.selected && *state.selected == track.id;
    d.missing = state.missing.count(track.id.value) > 0;
    d.pausePlayed = row + 1 < static_cast<int>(t.size()); // the last track's pause is not played
    d.showPause = list != ListId::Unplaced;
    r->setData(d);
    return r;
}

void SideListComponent::selectedRowsChanged(int lastRowSelected)
{
    if (syncing)
        return;
    const auto& t = tracks();
    if (lastRowSelected >= 0 && lastRowSelected < static_cast<int>(t.size()))
        state.select(t[static_cast<std::size_t>(lastRowSelected)].id);
}

bool SideListComponent::handleKey(const juce::KeyPress& key)
{
    if (!key.getModifiers().isAltDown() || !state.selected || rowOfSelection() < 0)
        return false;
    const auto id = *state.selected;
    const auto code = key.getKeyCode();
    if (code == juce::KeyPress::upKey)
        return controller.moveUp(id) || true;
    if (code == juce::KeyPress::downKey)
        return controller.moveDown(id) || true;
    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
        return controller.moveToOtherSide(id) || true;
    return false;
}

void SideListComponent::paint(juce::Graphics& g)
{
    RackLookAndFeel::drawBoxWithTitle(g, boxBounds(), title, RackLookAndFeel::TitleSide::bottom);
}

void SideListComponent::paintOverChildren(juce::Graphics& g)
{
    if (list == ListId::Unplaced && tracks().empty())
    {
        g.setFont(RackLookAndFeel::silkscreenFont(8.5f, 0.1f));
        g.setColour(juce::Colour(0xff777777));
        g.drawText("ADD TRACKS OR DROP THEM HERE", listBox->getBounds(), juce::Justification::centred, false);
    }
    if (dropGap < 0)
        return;
    // The line sits between two rows: after row gap-1, or at the top for gap 0.
    int y = listBox->getY();
    const auto rows = getNumRows();
    if (dropGap > 0)
        y = listBox->getY() + listBox->getRowPosition(juce::jmin(dropGap, rows) - 1, true).getBottom();
    if (rows == 0)
        y = listBox->getY();
    g.setColour(fairy_juce::colours::amber);
    g.fillRect(listBox->getX() + 4, y - 1, listBox->getWidth() - 8, 3);
}

bool SideListComponent::isInterestedInDragSource(const SourceDetails& d)
{
    return d.description.isArray() && d.description.size() == 3;
}

int SideListComponent::gapAt(juce::Point<int> p) const
{
    const auto local = listBox->getLocalPoint(this, p);
    return juce::jlimit(0, static_cast<int>(tracks().size()), listBox->getInsertionIndexForPosition(local.x, local.y));
}

void SideListComponent::itemDragEnter(const SourceDetails& d)
{
    itemDragMove(d);
}

void SideListComponent::itemDragMove(const SourceDetails& d)
{
    const auto local = listBox->getLocalPoint(this, d.localPosition);
    if (auto* viewport = listBox->getViewport())
        viewport->autoScroll(local.x, local.y, 28, 10);
    const auto gap = gapAt(d.localPosition);
    if (gap != dropGap)
    {
        dropGap = gap;
        repaint();
    }
}

void SideListComponent::itemDragExit(const SourceDetails&)
{
    dropGap = -1;
    repaint();
}

void SideListComponent::itemDropped(const SourceDetails& d)
{
    const auto gap = gapAt(d.localPosition);
    dropGap = -1;
    const TrackId id { static_cast<std::uint64_t>(static_cast<juce::int64>(d.description[0])) };
    const auto sourceList = static_cast<ListId>(static_cast<int>(d.description[1]));
    const auto sourceIndex = static_cast<std::size_t>(static_cast<int>(d.description[2]));
    const auto index = dropIndex(sourceList == list, sourceIndex, static_cast<std::size_t>(gap));
    if (controller.moveTrack(id, { list, index }))
        state.select(id);
    repaint();
}
} // namespace reeltease::ui
