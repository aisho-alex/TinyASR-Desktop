#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

class PlaceholderPage final : public juce::Component
{
public:
    PlaceholderPage(const juce::String& titleText, const juce::String& descriptionText);

    void resized() override;

private:
    juce::Label title;
    juce::Label description;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PlaceholderPage)
};
