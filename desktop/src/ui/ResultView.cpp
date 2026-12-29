#include "ui/ResultView.h"

namespace
{
juce::String formatDuration(double seconds)
{
    const auto totalSeconds = static_cast<int>(seconds + 0.5);
    const auto hours = totalSeconds / 3600;
    const auto minutes = totalSeconds / 60 % 60;
    const auto remainingSeconds = totalSeconds % 60;
    if (hours > 0)
        return juce::String::formatted("%d:%02d:%02d", hours, minutes, remainingSeconds);
    return juce::String::formatted("%d:%02d", minutes, remainingSeconds);
}
} // namespace

ResultView::ResultView()
{
    information.setFont(juce::FontOptions(14.0f));
    information.setMinimumHorizontalScale(0.55F);
    addAndMakeVisible(information);

    copyButton.onClick = [this]
    {
        if (textEditor.getText().isNotEmpty())
            juce::SystemClipboard::copyTextToClipboard(textEditor.getText());
    };
    addAndMakeVisible(copyButton);

    textEditor.setMultiLine(true);
    textEditor.setReadOnly(true);
    textEditor.setScrollbarsShown(true);
    textEditor.setCaretVisible(false);
    textEditor.setPopupMenuEnabled(true);
    textEditor.setFont(juce::FontOptions(17.0f));
    textEditor.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    textEditor.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(textEditor);

    setVisible(false);
}

void ResultView::showResult(const desktop::asr::TranscriptionResult& result, const juce::String& source,
                            const juce::String& sourceName, std::optional<double> durationSeconds)
{
    auto summary = juce::String(u8"Язык: ") + juce::String::fromUTF8(result.language.c_str());
    if (result.languageProbability.has_value())
        summary += juce::String::formatted(" (%.1f%%)", *result.languageProbability * 100.0);
    summary += juce::String(u8"  •  Источник: ") + source;
    if (sourceName.isNotEmpty())
        summary += juce::String(u8" — ") + sourceName;
    if (durationSeconds.has_value())
        summary += juce::String(u8"  •  Длительность: ") + formatDuration(*durationSeconds);

    information.setText(summary, juce::dontSendNotification);
    setText(juce::String::fromUTF8(result.text.c_str()));
}

void ResultView::showInterim(const std::string& language, const std::vector<desktop::asr::Word>& words)
{
    information.setText(juce::String(u8"Язык: ") + juce::String::fromUTF8(language.c_str())
                            + juce::String(u8"  •  Распознавание…"),
                        juce::dontSendNotification);
    setText(juce::String::fromUTF8(desktop::asr::wordsToText(words).c_str()));
}

void ResultView::clear()
{
    textEditor.clear();
    information.setText(juce::String(), juce::dontSendNotification);
    copyButton.setEnabled(false);
    setVisible(false);
}

void ResultView::setText(const juce::String& text)
{
    textEditor.setText(text, false);
    textEditor.moveCaretToTop(false);
    copyButton.setEnabled(text.isNotEmpty());
    setVisible(true);
}

void ResultView::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop(34);
    copyButton.setBounds(header.removeFromRight(170).reduced(0, 2));
    information.setBounds(header.reduced(0, 2));
    textEditor.setBounds(area);
}
