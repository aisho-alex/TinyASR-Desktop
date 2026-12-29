#include "ui/SettingsPage.h"

namespace
{
void configureSlider(juce::Slider& slider, double minimum, double maximum, double step,
                     const juce::String& suffix = {})
{
    slider.setRange(minimum, maximum, step);
    slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 72, 24);
    slider.setTextValueSuffix(suffix);
}
} // namespace

SettingsPage::SettingsPage(std::shared_ptr<desktop::settings::Store> settingsStore)
    : settings(std::move(settingsStore))
{
    title.setText(juce::String(u8"Настройки"), juce::dontSendNotification);
    title.setFont(juce::FontOptions(24.0f, juce::Font::bold));
    addAndMakeVisible(title);

    explanation.setText(juce::String(u8"Изменения применяются сразу, когда нет активных задач."),
                        juce::dontSendNotification);
    addAndMakeVisible(explanation);

    beamLabel.setText(juce::String(u8"Beam search"), juce::dontSendNotification);
    beamLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(beamLabel);
    configureSlider(beamSlider, 1, 32, 1);
    addAndMakeVisible(beamSlider);

    threadsLabel.setText(juce::String(u8"CPU-потоки"), juce::dontSendNotification);
    threadsLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(threadsLabel);
    configureSlider(threadsSlider, 1, 64, 1);
    addAndMakeVisible(threadsSlider);

    scoreLabel.setText(juce::String(u8"Context score"), juce::dontSendNotification);
    scoreLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(scoreLabel);
    configureSlider(scoreSlider, 0.0, 10.0, 0.1);
    addAndMakeVisible(scoreSlider);

    addAndMakeVisible(paragraphsButton);

    titleLabel.setText(juce::String(u8"Контекст: название"), juce::dontSendNotification);
    titleLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(titleLabel);
    titleEditor.setMultiLine(false);
    addAndMakeVisible(titleEditor);

    descriptionLabel.setText(juce::String(u8"Контекст: описание"), juce::dontSendNotification);
    descriptionLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(descriptionLabel);
    descriptionEditor.setMultiLine(true);
    descriptionEditor.setScrollbarsShown(true);
    addAndMakeVisible(descriptionEditor);

    captionLabel.setText(juce::String(u8"Контекст: подпись"), juce::dontSendNotification);
    captionLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(captionLabel);
    captionEditor.setMultiLine(false);
    addAndMakeVisible(captionEditor);

    saveButton.onClick = [this] { saveSettings(); };
    addAndMakeVisible(saveButton);
    defaultsButton.onClick = [this] { loadControls({}); showStatus(juce::String(u8"Нажмите «Сохранить и применить»")); };
    addAndMakeVisible(defaultsButton);

    statusLabel.setMinimumHorizontalScale(0.6F);
    addAndMakeVisible(statusLabel);
    pathLabel.setText(settings->getFile().getFullPathName(), juce::dontSendNotification);
    pathLabel.setTooltip(settings->getFile().getFullPathName());
    pathLabel.setMinimumHorizontalScale(0.5F);
    pathLabel.setColour(juce::Label::textColourId, findColour(juce::Label::textColourId).withAlpha(0.65F));
    addAndMakeVisible(pathLabel);

    loadControls(settings->load());
    if (! settings->isValid())
        showStatus(juce::String(u8"Файл настроек повреждён или недоступен; будут использованы безопасные значения"), true);
}

void SettingsPage::loadControls(const desktop::settings::AppSettings& value)
{
    beamSlider.setValue(value.beam, juce::dontSendNotification);
    threadsSlider.setValue(value.threads, juce::dontSendNotification);
    scoreSlider.setValue(value.contextScore, juce::dontSendNotification);
    paragraphsButton.setToggleState(value.paragraphs, juce::dontSendNotification);
    titleEditor.setText(value.title, false);
    descriptionEditor.setText(value.description, false);
    captionEditor.setText(value.caption, false);
}

void SettingsPage::saveSettings()
{
    desktop::settings::AppSettings value;
    value.beam = static_cast<std::uint32_t>(beamSlider.getValue());
    value.threads = static_cast<std::uint32_t>(threadsSlider.getValue());
    value.contextScore = static_cast<float>(scoreSlider.getValue());
    value.paragraphs = paragraphsButton.getToggleState();
    value.title = titleEditor.getText();
    value.description = descriptionEditor.getText();
    value.caption = captionEditor.getText();

    if (onSettingsChanged)
    {
        const auto error = onSettingsChanged(value);
        if (error.isNotEmpty())
        {
            showStatus(error, true);
            return;
        }
    }
    showStatus(juce::String(u8"Настройки сохранены и применены"));
}

void SettingsPage::showStatus(const juce::String& message, bool isError)
{
    statusLabel.setColour(juce::Label::textColourId,
                          isError ? juce::Colour(0xffc63f3f) : findColour(juce::Label::textColourId));
    statusLabel.setText(message, juce::dontSendNotification);
    statusLabel.setTooltip(message);
}

void SettingsPage::resized()
{
    auto area = getLocalBounds().reduced(24, 18);
    title.setBounds(area.removeFromTop(34));
    area.removeFromTop(4);
    explanation.setBounds(area.removeFromTop(28));
    area.removeFromTop(8);

    auto beam = area.removeFromTop(34);
    beamLabel.setBounds(beam.removeFromLeft(180));
    beamSlider.setBounds(beam);
    area.removeFromTop(6);
    auto threads = area.removeFromTop(34);
    threadsLabel.setBounds(threads.removeFromLeft(180));
    threadsSlider.setBounds(threads);
    area.removeFromTop(6);
    auto score = area.removeFromTop(34);
    scoreLabel.setBounds(score.removeFromLeft(180));
    scoreSlider.setBounds(score);
    area.removeFromTop(6);
    paragraphsButton.setBounds(area.removeFromTop(30));
    area.removeFromTop(6);

    auto contextTitle = area.removeFromTop(34);
    titleLabel.setBounds(contextTitle.removeFromLeft(180));
    titleEditor.setBounds(contextTitle);
    area.removeFromTop(6);
    auto description = area.removeFromTop(70);
    descriptionLabel.setBounds(description.removeFromLeft(180));
    descriptionEditor.setBounds(description);
    area.removeFromTop(6);
    auto caption = area.removeFromTop(34);
    captionLabel.setBounds(caption.removeFromLeft(180));
    captionEditor.setBounds(caption);
    area.removeFromTop(10);

    auto buttons = area.removeFromTop(38);
    saveButton.setBounds(buttons.removeFromLeft(220));
    buttons.removeFromLeft(10);
    defaultsButton.setBounds(buttons.removeFromLeft(150));
    area.removeFromTop(6);
    statusLabel.setBounds(area.removeFromTop(30));
    pathLabel.setBounds(area.removeFromTop(28));
}
