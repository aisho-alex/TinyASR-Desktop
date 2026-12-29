#pragma once

#include "settings/SettingsStore.h"
#include "ui/FilePage.h"
#include "ui/HistoryPage.h"
#include "ui/MicrophonePage.h"
#include "ui/SettingsPage.h"

class MainComponent final : public juce::Component,
                            public juce::KeyListener,
                            private juce::DarkModeSettingListener
{
public:
    explicit MainComponent(std::shared_ptr<desktop::settings::Store> settings);
    ~MainComponent() override;

    using juce::Component::keyPressed;

    void openFile(const juce::File& file);

    void resized() override;
    bool keyPressed(const juce::KeyPress& key, juce::Component* originatingComponent) override;

private:
    void rebuildWorkPages(std::shared_ptr<desktop::asr::AsrModel> model, const juce::String& modelError);
    juce::String applySettings(const desktop::settings::AppSettings& settings);
    void applyTheme();
    void installHotkeys(juce::Component& component);
    void darkModeSettingChanged() override;

    class Tabs final : public juce::TabbedComponent
    {
    public:
        Tabs()
            : juce::TabbedComponent(juce::TabbedButtonBar::TabsAtTop)
        {
        }

        void currentTabChanged(int index, const juce::String&) override
        {
            if (onTabChanged)
                onTabChanged(index);
        }

        std::function<void(int)> onTabChanged;
    };

    std::shared_ptr<desktop::settings::Store> settings;
    desktop::settings::AppSettings appSettings;
    std::unique_ptr<juce::LookAndFeel_V4> lookAndFeel;
    Tabs tabs;
    FilePage* filePage = nullptr;
    MicrophonePage* microphonePage = nullptr;
    HistoryPage* historyPage = nullptr;
    SettingsPage* settingsPage = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
