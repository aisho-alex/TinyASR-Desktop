#pragma once

#include "asr/FileTranscriptionRunner.h"

#include <juce_core/juce_core.h>

#include <atomic>

namespace desktop::asr
{
enum class TranscriptionCompletion
{
    completed,
    cancelled,
    failed
};

struct TranscriptionOutcome
{
    TranscriptionCompletion completion = TranscriptionCompletion::failed;
    std::optional<TranscriptionResult> result;
    std::string error;
};

class TranscriptionWorker final : private juce::Thread
{
public:
    // All callbacks run on the worker thread. UI listeners must repost them to MessageManager.
    struct Callbacks
    {
        std::function<void(const TranscriptionProgress&)> onProgress;
        std::function<void(const std::vector<Word>&)> onWords;
        std::function<void(TranscriptionOutcome)> onFinished;
    };

    explicit TranscriptionWorker(const AsrModel& model);
    TranscriptionWorker(const AsrModel& model, audio::MediaTools tools);
    ~TranscriptionWorker() override;

    bool start(FileTranscriptionRequest request, Callbacks callbacks);
    void cancel() noexcept;
    bool isTranscribing() const noexcept;

private:
    void run() override;

    const AsrModel& model;
    audio::AudioDecoder decoder;
    FileTranscriptionRequest request;
    Callbacks callbacks;
    std::atomic<bool> cancelled { false };
};
} // namespace desktop::asr
