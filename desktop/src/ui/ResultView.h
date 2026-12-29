#pragma once

#include "asr/AsrTypes.h"

#include <juce_gui_extra/juce_gui_extra.h>

class ResultView final : public juce::Component
{
public:
    ResultView();

    void showResult(const desktop::asr::TranscriptionResult& result, const juce::String& source,
                    const juce::String& sourceName, std::optional<double> durationSeconds);
    void showInterim(const std::string& language, const std::vector<desktop::asr::Word>& words);
    void clear();
    void resized() override;

private:
    void setText(const juce::String& text);

    juce::Label information;
    juce::TextButton copyButton { juce::String(u8"Копировать текст") };
    juce::TextEditor textEditor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ResultView)
};
