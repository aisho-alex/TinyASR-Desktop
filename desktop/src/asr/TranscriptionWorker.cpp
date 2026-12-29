#include "asr/TranscriptionWorker.h"

#include <utility>

namespace desktop::asr
{
TranscriptionWorker::TranscriptionWorker(const AsrModel& asrModel)
    : TranscriptionWorker(asrModel, audio::MediaTools::resolve())
{
}

TranscriptionWorker::TranscriptionWorker(const AsrModel& asrModel, audio::MediaTools tools)
    : juce::Thread("TinyASR file transcription"), model(asrModel), decoder(std::move(tools))
{
}

TranscriptionWorker::~TranscriptionWorker()
{
    cancel();
    stopThread();
}

bool TranscriptionWorker::start(FileTranscriptionRequest newRequest, Callbacks newCallbacks)
{
    if (isThreadRunning())
        return false;

    request = std::move(newRequest);
    callbacks = std::move(newCallbacks);
    cancelled.store(false, std::memory_order_release);
    return startThread();
}

void TranscriptionWorker::cancel() noexcept
{
    cancelled.store(true, std::memory_order_release);
    signalThreadShouldExit();
}

bool TranscriptionWorker::isTranscribing() const noexcept
{
    return isThreadRunning();
}

void TranscriptionWorker::run()
{
    TranscriptionOutcome outcome;

    try
    {
        outcome.result = FileTranscriptionRunner::run(
            model, decoder, request,
            {
                [this]
                {
                    return cancelled.load(std::memory_order_acquire) || threadShouldExit();
                },
                callbacks.onProgress,
                callbacks.onWords
            });
        outcome.completion = TranscriptionCompletion::completed;
    }
    catch (const OperationCancelled&)
    {
        outcome.completion = TranscriptionCompletion::cancelled;
    }
    catch (const std::exception& error)
    {
        outcome.completion = TranscriptionCompletion::failed;
        outcome.error = error.what();
    }
    catch (...)
    {
        outcome.completion = TranscriptionCompletion::failed;
        outcome.error = "Неизвестная ошибка транскрибации";
    }

    if (callbacks.onFinished)
    {
        try
        {
            callbacks.onFinished(std::move(outcome));
        }
        catch (...)
        {
            // A UI callback must not terminate the worker thread.
        }
    }
}
} // namespace desktop::asr
