#pragma once

#include "asr/AsrTypes.h"
#include "settings/SettingsStore.h"

#include <juce_gui_extra/juce_gui_extra.h>

class ResultView final : public juce::Component,
                         private juce::Timer
{
public:
    ResultView();
    ~ResultView() override;

    void showResult(const desktop::asr::TranscriptionResult& result, const juce::String& source,
                    const juce::String& sourceName, std::optional<double> durationSeconds);
    void showInterim(const std::string& language, const std::vector<desktop::asr::Word>& words);
    void setSettingsStore(std::shared_ptr<desktop::settings::Store> settings);
    void copyText();
    void clear();
    void resized() override;

private:
    enum class ViewMode
    {
        text,
        timestamps,
        json
    };

    class WordTableModel final : public juce::TableListBoxModel
    {
    public:
        explicit WordTableModel(ResultView& owner);
        int getNumRows() override;
        void paintRowBackground(juce::Graphics& graphics, int rowNumber, int width, int height,
                                bool rowIsSelected) override;
        void paintCell(juce::Graphics& graphics, int rowNumber, int columnId, int width, int height,
                       bool rowIsSelected) override;

    private:
        ResultView& resultView;
    };

    void setViewMode(ViewMode mode);
    void updatePanels();
    void updateJsonPanel();
    void updateControls();
    desktop::asr::TranscriptionResult makeCurrentResult() const;
    void saveDocument(bool json);
    void saveToFile(const juce::File& file, bool json);
    void showOperationStatus(const juce::String& message, bool isError = false);
    void timerCallback() override;

    std::optional<desktop::asr::TranscriptionResult> finalResult;
    std::vector<desktop::asr::Word> currentWords;
    std::string currentLanguage;
    std::optional<double> currentProbability;
    juce::String sourceName;
    juce::String displayText;
    ViewMode viewMode = ViewMode::text;
    std::shared_ptr<desktop::settings::Store> settings;

    juce::Label information;
    juce::TextButton copyButton { juce::String(u8"Копировать") };
    juce::TextButton timestampsButton { juce::String(u8"Таймкоды") };
    juce::TextButton jsonButton { "JSON" };
    juce::TextButton exportTextButton { juce::String(u8"Экспорт TXT") };
    juce::TextButton exportJsonButton { juce::String(u8"Экспорт JSON") };
    juce::Label operationStatus;
    juce::TextEditor textEditor;
    WordTableModel tableModel { *this };
    juce::TableListBox wordsTable;
    juce::TextEditor jsonEditor;
    std::unique_ptr<juce::FileChooser> saveChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ResultView)
};
