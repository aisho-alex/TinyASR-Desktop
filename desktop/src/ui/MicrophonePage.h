#pragma once

#include "audio/MicrophoneTranscriber.h"
#include "ui/ResultView.h"

class MicrophonePage final : public juce::Component,
                             private juce::Timer
{
public:
    MicrophonePage(std::shared_ptr<desktop::asr::AsrModel> model, const juce::String& initialError,
                   std::shared_ptr<desktop::settings::Store> settings, desktop::asr::StreamingOptions options);
    ~MicrophonePage() override;

    void toggleRecording();
    bool isBusy() const noexcept;
    ResultView& getResultView() noexcept;

    std::function<bool(const desktop::asr::TranscriptionResult&, const juce::String&, double,
                       std::uint32_t)> onTranscriptionCompleted;

    void resized() override;

private:
    class LevelMeter final : public juce::Component
    {
    public:
        void setLevels(float rms, float peak);
        void paint(juce::Graphics& graphics) override;

    private:
        float rmsLevel = 0.0F;
        float peakLevel = 0.0F;
    };

    void refreshDevices();
    void requestStart();
    void startRecording();
    void stopRecording();
    void updateControls();
    void updateCommittedView();
    void showError(const juce::String& message);

    void handleCommit(const std::vector<desktop::asr::Word>& words);
    void handleReplace(const std::vector<desktop::asr::Word>& words);
    void handlePartial(const std::vector<desktop::asr::Word>& words);
    void handleLanguage(const desktop::asr::LanguageDetection& detection);
    void handleFinished(desktop::audio::MicrophoneOutcome outcome);
    void timerCallback() override;

    std::shared_ptr<desktop::asr::AsrModel> model;
    std::shared_ptr<desktop::settings::Store> settings;
    desktop::asr::StreamingOptions streamingOptions;
    std::unique_ptr<desktop::audio::MicrophoneTranscriber> transcriber;
    std::vector<desktop::asr::Word> committedWords;
    std::optional<desktop::asr::LanguageDetection> detection;
    std::string currentLanguage = "auto";
    bool recording = false;
    bool stopping = false;
    double recordingStartedMs = 0.0;
    double finalDuration = 0.0;
    std::uint64_t lastDroppedSamples = 0;
    int refreshCountdown = 0;

    juce::Label title;
    juce::Label deviceLabel;
    juce::ComboBox deviceCombo;
    juce::TextButton refreshButton { juce::String(u8"Обновить") };
    juce::Label languageLabel;
    juce::ComboBox languageCombo;
    juce::TextButton startButton { juce::String(u8"Start") };
    juce::TextButton stopButton { juce::String(u8"Stop") };
    LevelMeter levelMeter;
    juce::Label levelLabel;
    juce::Label statusLabel;
    juce::Label timeLabel;
    juce::Label partialTitle;
    juce::TextEditor partialEditor;
    juce::Label errorLabel;
    ResultView resultView;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MicrophonePage)
};
