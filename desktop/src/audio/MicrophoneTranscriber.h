#pragma once

#include "asr/LanguageIdentifier.h"
#include "asr/StreamingResultAccumulator.h"
#include "asr/StreamingSession.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>

namespace desktop::audio
{
enum class MicrophoneCompletion
{
    completed,
    cancelled,
    failed
};

struct MicrophoneOutcome
{
    MicrophoneCompletion completion = MicrophoneCompletion::failed;
    std::optional<asr::TranscriptionResult> result;
    double durationSeconds = 0.0;
    std::string error;
};

class MicrophoneTranscriber final : private juce::Thread,
                                    private juce::AudioIODeviceCallback,
                                    private juce::ChangeListener
{
public:
    struct Callbacks
    {
        std::function<void(const std::vector<asr::Word>&)> onCommit;
        std::function<void(const std::vector<asr::Word>&)> onReplace;
        std::function<void(const std::vector<asr::Word>&)> onPartial;
        std::function<void(double, double)> onEndOfTurn;
        std::function<void(const asr::LanguageDetection&)> onLanguageDetected;
        std::function<void(MicrophoneOutcome)> onFinished;
    };

    explicit MicrophoneTranscriber(const asr::AsrModel& model);
    ~MicrophoneTranscriber() override;

    juce::StringArray getInputDeviceNames();
    juce::String getInitialisationError() const;

    void start(const juce::String& inputDeviceName, std::string language,
               asr::StreamingOptions options, Callbacks callbacks);
    void stop() noexcept;
    void abort() noexcept;

    bool isActive() const noexcept;
    bool isCapturing() const noexcept;
    float getRmsLevel() const noexcept;
    float getPeakLevel() const noexcept;
    std::uint64_t getDroppedSampleCount() const noexcept;

private:
    static constexpr int fifoCapacity = 60 * asr::sampleRate + 1;

    void selectInputDevice(const juce::String& inputDeviceName);
    void run() override;
    void emitEvents(const std::vector<asr::StreamingEvent>& events, asr::StreamingResultAccumulator& accumulator);

    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData, int numInputChannels,
                                          float* const* outputChannelData, int numOutputChannels,
                                          int numSamples, const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceStopped() override;
    void audioDeviceError(const juce::String& errorMessage) override;
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;

    const asr::AsrModel& model;
    juce::AudioDeviceManager deviceManager;
    juce::String initialisationError;
    juce::String selectedDevice;
    std::string language;
    asr::StreamingOptions options;
    Callbacks callbacks;

    juce::AbstractFifo fifo { fifoCapacity };
    std::vector<float> fifoStorage = std::vector<float>(fifoCapacity);
    std::vector<float> monoInput;
    std::vector<float> resampledInput;
    juce::LagrangeInterpolator interpolator;
    int bufferCapacity = 0;
    double resamplingRatio = 1.0;

    std::atomic<bool> active { false };
    std::atomic<bool> capturing { false };
    std::atomic<bool> stopRequested { false };
    std::atomic<bool> abortRequested { false };
    std::atomic<bool> deviceError { false };
    std::atomic<float> rmsLevel { 0.0F };
    std::atomic<float> peakLevel { 0.0F };
    std::atomic<std::uint64_t> droppedSamples { 0 };
};
} // namespace desktop::audio
