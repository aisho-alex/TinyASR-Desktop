#pragma once

#include "history/HistoryStore.h"
#include "ui/ResultView.h"

using HistorySource = desktop::history::Source;
using HistoryEntry = desktop::history::Record;

class HistoryPage final : public juce::Component,
                          private juce::ListBoxModel,
                          private juce::Timer
{
public:
    explicit HistoryPage(std::shared_ptr<desktop::settings::Store> settings);

    void focusSearch();
    ResultView& getResultView() noexcept;

    bool addFileResult(const desktop::asr::TranscriptionResult& result, const juce::File& sourceFile,
                       std::optional<double> durationSeconds, std::uint32_t threads);
    bool addMicrophoneResult(const desktop::asr::TranscriptionResult& result, const juce::String& deviceName,
                             double durationSeconds, std::uint32_t threads);
    void resized() override;

private:
    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& graphics, int width, int height,
                          bool rowIsSelected) override;
    void selectedRowsChanged(int lastRowSelected) override;

    desktop::history::Query makeQuery() const;
    void reload(std::optional<std::int64_t> selectId = std::nullopt);
    void updateLanguageFilter();
    void updateButtons();
    void confirmDelete();
    void confirmClear();
    void showStoreError();
    void timerCallback() override;

    std::unique_ptr<desktop::history::Store> store;
    std::shared_ptr<desktop::settings::Store> settings;
    std::vector<HistoryEntry> entries;

    juce::Label title;
    juce::Label searchLabel;
    juce::TextEditor searchEditor;
    juce::ComboBox sourceCombo;
    juce::ComboBox languageCombo;
    juce::ComboBox periodCombo;
    juce::TextButton deleteButton { juce::String(u8"Удалить") };
    juce::TextButton clearButton { juce::String(u8"Очистить всё") };
    juce::Label description;
    juce::ListBox entriesList;
    ResultView resultView;
    juce::ScopedMessageBox confirmationBox;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HistoryPage)
};
