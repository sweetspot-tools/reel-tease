#include <set>
#include <catch2/catch_test_macros.hpp>

#include <cstdlib>

#include <juce_gui_basics/juce_gui_basics.h>

#include "MainComponent.h"

using namespace reeltease;

namespace
{
CassetteProject sample()
{
    CassetteProject p;
    const char* titles[] = { "Midnight Run", "Glass Rain", "Neon Pier", "Slow Tide", "Paper Moon", "Afterglow", "Low Orbit" };
    int i = 0;
    for (auto* t : titles)
    {
        Track tr;
        tr.id = p.allocateTrackId();
        tr.title = t;
        tr.artist = "Artist";
        tr.duration = Duration::fromSeconds(240 + 37 * i);
        (i < 3 ? p.sideA.tracks : i < 6 ? p.sideB.tracks : p.unplaced).push_back(tr);
        ++i;
    }
    return p;
}

int distinctColours(const juce::Image& img)
{
    std::set<juce::uint32> seen;
    for (int y = 0; y < img.getHeight(); y += 3)
        for (int x = 0; x < img.getWidth(); x += 3)
            seen.insert(img.getPixelAt(x, y).getARGB());
    return static_cast<int>(seen.size());
}

void renderAt(int w, int h, const char* name)
{
    juce::ScopedJuceInitialiser_GUI gui;
    ui::MainComponent main(sample());
    main.setSize(w, h);
    auto image = main.createComponentSnapshot(main.getLocalBounds(), false, 1.0f);
    CHECK(image.getWidth() == w);
    CHECK(distinctColours(image) > 20); // not a blank panel
    if (const char* dir = std::getenv("REEL_TEASE_RENDER_DIR"))
    {
        juce::File out = juce::File(dir).getChildFile(name);
        juce::FileOutputStream stream(out);
        stream.setPosition(0);
        stream.truncate();
        juce::PNGImageFormat().writeImageToStream(image, stream);
    }
}
} // namespace

TEST_CASE("the arrange view renders at normal and narrow sizes", "[ui]")
{
    renderAt(1000, 628, "arrange-normal.png");
    renderAt(720, 480, "arrange-narrow.png");
}

TEST_CASE("controller edits show up in the lists", "[ui]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    ui::MainComponent main(sample());
    main.setSize(1000, 628);
    main.getController().moveTrack(TrackId { 1 }, { ListId::SideB, 0 });
    CHECK(main.getController().project().sideB.tracks.front().id.value == 1);
    main.getState().select(TrackId { 1 });
    CHECK(main.getState().selected->value == 1);
}
