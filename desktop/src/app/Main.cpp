#include "MainComponent.h"
#include "settings/SettingsStore.h"

#include <juce_gui_extra/juce_gui_extra.h>

class TinyASRDesktopApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override
    {
        return JUCE_APPLICATION_NAME_STRING;
    }

    const juce::String getApplicationVersion() override
    {
        return JUCE_APPLICATION_VERSION_STRING;
    }

    bool moreThanOneInstanceAllowed() override
    {
        return false;
    }

    void initialise(const juce::String& parameters) override
    {
        juce::String initialFile;
        if (parameters.trim().startsWith("--open "))
            initialFile = parameters.trim().substring(7).trim().unquoted();
        mainWindow = std::make_unique<MainWindow>(getApplicationName(), initialFile);
    }

    void shutdown() override
    {
        mainWindow.reset();
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    void anotherInstanceStarted(const juce::String&) override
    {
        if (mainWindow != nullptr)
            mainWindow->toFront(true);
    }

private:
    class MainWindow final : public juce::DocumentWindow
    {
    public:
        explicit MainWindow(const juce::String& name, const juce::String& initialFile)
            : juce::DocumentWindow(
                  name,
                  juce::Desktop::getInstance().getDefaultLookAndFeel().findColour(
                      juce::ResizableWindow::backgroundColourId),
                  juce::DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar(true);
            setResizable(true, true);
            setResizeLimits(760, 520, 3840, 2160);
            auto settings = std::make_shared<desktop::settings::Store>();
            setContentOwned(new MainComponent(settings), true);
            centreWithSize(juce::jlimit(760, 3840, settings->getIntValue("window.width", 1040)),
                           juce::jlimit(520, 2160, settings->getIntValue("window.height", 720)));
            setVisible(true);
            getContentComponent()->grabKeyboardFocus();
            if (initialFile.isNotEmpty())
                static_cast<MainComponent*>(getContentComponent())->openFile(juce::File(initialFile));
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainWindow)
    };

    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION(TinyASRDesktopApplication)
