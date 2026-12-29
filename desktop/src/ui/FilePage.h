#pragma once

#include "asr/TranscriptionWorker.h"
#include "ui/ResultView.h"

#include <atomic>
#include <thread>

class FilePage final : public juce::Component,
                       public juce::FileDragAndDropTarget,
                       private juce::Timer
{
public:
    FilePage(std::shared_ptr<desktop::asr::AsrModel> model, const juce::String& initialError,
             std::shared_ptr<desktop::settings::Store> settings, desktop::asr::TranscriptionOptions options);
    ~FilePage() override;

    void openFileDialog();
    void openFile(const juce::File& file);
    void cancelWithConfirmation();
    bool isBusy() const noexcept;
    ResultView& getResultView() noexcept;

    std::function<bool(const desktop::asr::TranscriptionResult&, const juce::File&,
                       std::optional<double>, std::uint32_t)> onTranscriptionCompleted;

    void resized() override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    void chooseFile();
    void setSelectedFile(const juce::File& file);
    void startTranscription();
    void cancelTranscription();
    void updateControls();
    void updateFileDetails();
    void startMetadataProbe();
    void joinMetadataProbe();

    void handleProgress(const desktop::asr::TranscriptionProgress& progress);
    void handleWords(const std::vector<desktop::asr::Word>& words);
    void handleFinished(desktop::asr::TranscriptionOutcome outcome);
    void showError(const juce::String& message);
    void showNotification(const juce::String& message, bool isError = false);
    void timerCallback() override;

    std::shared_ptr<desktop::asr::AsrModel> model;
    std::shared_ptr<desktop::settings::Store> settings;
    desktop::asr::TranscriptionOptions transcriptionOptions;
    std::unique_ptr<desktop::asr::TranscriptionWorker> worker;
    std::unique_ptr<desktop::audio::AudioDecoder> metadataDecoder;
    std::unique_ptr<juce::FileChooser> fileChooser;
    std::thread metadataProbe;
    std::atomic<bool> metadataCancelled { false };
    std::uint64_t metadataGeneration = 0;

    juce::File selectedFile;
    std::optional<double> totalDuration;
    bool metadataProbing = false;
    std::vector<desktop::asr::Word> currentWords;
    std::string currentLanguage = "auto";
    bool running = false;
    bool cancelRequested = false;

    juce::Label title;
    juce::Label notification;
    juce::TextButton chooseButton { juce::String(u8"Выбрать файл…") };
    juce::Label dropHint;
    juce::Label fileNameLabel;
    juce::Label fileDetailsLabel;
    juce::Label filePathLabel;
    juce::Label languageLabel;
    juce::ComboBox languageCombo;
    juce::TextButton startButton { juce::String(u8"Начать") };
    juce::TextButton cancelButton { juce::String(u8"Отмена") };
    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };
    juce::Label statusLabel;
    juce::Label timeLabel;
    juce::Label errorLabel;
    ResultView resultView;
    juce::ScopedMessageBox cancelConfirmation;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FilePage)
};
