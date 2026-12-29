#pragma once

#include "ui/ResultView.h"

enum class HistorySource
{
    file,
    microphone
};

struct HistoryEntry
{
    juce::Time created = juce::Time::getCurrentTime();
    desktop::asr::TranscriptionResult result;
    HistorySource source = HistorySource::file;
    juce::File sourceFile;
    juce::String sourceName;
    std::optional<double> durationSeconds;
};

class HistoryPage final : public juce::Component,
                          private juce::ListBoxModel
{
public:
    HistoryPage();

    void addFileResult(const desktop::asr::TranscriptionResult& result, const juce::File& sourceFile,
                       std::optional<double> durationSeconds);
    void addMicrophoneResult(const desktop::asr::TranscriptionResult& result, const juce::String& deviceName,
                             double durationSeconds);
    void resized() override;

private:
    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& graphics, int width, int height,
                          bool rowIsSelected) override;
    void selectedRowsChanged(int lastRowSelected) override;

    juce::Label title;
    juce::Label description;
    juce::ListBox entriesList;
    ResultView resultView;
    std::vector<HistoryEntry> entries;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HistoryPage)
};
