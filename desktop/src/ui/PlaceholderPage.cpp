#include "PlaceholderPage.h"

PlaceholderPage::PlaceholderPage(const juce::String& titleText, const juce::String& descriptionText)
{
    title.setText(titleText, juce::dontSendNotification);
    title.setFont(juce::FontOptions(28.0f, juce::Font::bold));
    title.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(title);

    description.setText(descriptionText, juce::dontSendNotification);
    description.setFont(juce::FontOptions(17.0f));
    description.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(description);
}

void PlaceholderPage::resized()
{
    auto content = getLocalBounds().reduced(48);
    const auto height = 150;
    auto block = content.withSizeKeepingCentre(juce::jmin(content.getWidth(), 760), height);

    title.setBounds(block.removeFromTop(56));
    description.setBounds(block.removeFromTop(80));
}
