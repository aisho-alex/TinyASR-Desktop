#pragma once

#include "settings/SettingsStore.h"

#include <juce_gui_extra/juce_gui_extra.h>

class SettingsPage final : public juce::Component
{
public:
    explicit SettingsPage(std::shared_ptr<desktop::settings::Store> settings);

    std::function<juce::String(const desktop::settings::AppSettings&)> onSettingsChanged;
    void resized() override;

private:
    void loadControls(const desktop::settings::AppSettings& settings);
    void saveSettings();
    void showStatus(const juce::String& message, bool isError = false);

    std::shared_ptr<desktop::settings::Store> settings;

    juce::Label title;
    juce::Label explanation;
    juce::Label beamLabel;
    juce::Slider beamSlider;
    juce::Label threadsLabel;
    juce::Slider threadsSlider;
    juce::Label scoreLabel;
    juce::Slider scoreSlider;
    juce::ToggleButton paragraphsButton { juce::String(u8"Разбивка на строки и абзацы (tinypar)") };
    juce::Label titleLabel;
    juce::TextEditor titleEditor;
    juce::Label descriptionLabel;
    juce::TextEditor descriptionEditor;
    juce::Label captionLabel;
    juce::TextEditor captionEditor;
    juce::TextButton saveButton { juce::String(u8"Сохранить и применить") };
    juce::TextButton defaultsButton { juce::String(u8"По умолчанию") };
    juce::Label statusLabel;
    juce::Label pathLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SettingsPage)
};
