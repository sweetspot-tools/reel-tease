#include <juce_gui_basics/juce_gui_basics.h>

#include "Product.h"

namespace
{
class MainWindow final : public juce::DocumentWindow
{
public:
    MainWindow()
        : DocumentWindow(juce::String(reeltease::productName().data(), reeltease::productName().size()),
                         juce::Colours::black, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar(true);
        setResizable(true, true);
        centreWithSize(1280, 800);
        setVisible(true);
    }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};

class ReelTeaseApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }

    void initialise(const juce::String&) override { window = std::make_unique<MainWindow>(); }
    void shutdown() override { window.reset(); }
    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<MainWindow> window;
};
} // namespace

START_JUCE_APPLICATION(ReelTeaseApplication)
