#include "asr/FileTranscriptionRunner.h"

#include "asr/LanguageIdentifier.h"

#include <algorithm>
#include <cmath>

namespace desktop::asr
{
namespace
{
void checkCancelled(const audio::CancellationCallback& shouldCancel)
{
    if (shouldCancel && shouldCancel())
        throw OperationCancelled();
}

void emitProgress(const FileTranscriptionCallbacks& callbacks, TranscriptionStage stage,
                  std::optional<double> fraction, double processedSeconds,
                  std::optional<double> totalSeconds)
{
    if (callbacks.onProgress)
        callbacks.onProgress({ stage, fraction, processedSeconds, totalSeconds });
}

void emitWords(const FileTranscriptionCallbacks& callbacks, const std::vector<Word>& words)
{
    if (! words.empty() && callbacks.onWords)
        callbacks.onWords(words);
}
} // namespace

TranscriptionResult FileTranscriptionRunner::run(const AsrModel& model, const audio::AudioDecoder& decoder,
                                                 const FileTranscriptionRequest& request,
                                                 FileTranscriptionCallbacks callbacks)
{
    checkCancelled(callbacks.shouldCancel);
    if (! request.input.existsAsFile())
        throw AsrError("Входной файл не найден: " + request.input.getFullPathName().toStdString());

    emitProgress(callbacks, TranscriptionStage::probing, std::nullopt, 0.0, std::nullopt);
    const auto duration = decoder.probeDuration(request.input, callbacks.shouldCancel);
    checkCancelled(callbacks.shouldCancel);

    auto language = request.language;
    std::optional<LanguageDetection> detection;
    if (language == "auto")
    {
        emitProgress(callbacks, TranscriptionStage::detectingLanguage, std::nullopt, 0.0, duration);
        std::vector<float> sample;
        sample.reserve(languageDetectionSamples);
        decoder.decode(request.input, 30.0,
                       [&](std::span<const float> pcm)
                       {
                           checkCancelled(callbacks.shouldCancel);
                           sample.insert(sample.end(), pcm.begin(), pcm.end());
                       },
                       callbacks.shouldCancel);
        checkCancelled(callbacks.shouldCancel);

        LanguageIdentifier identifier(model.getResources(), model.getThreadCount());
        detection = identifier.detect(sample, model.getLanguages());
        language = detection->language;
    }

    checkCancelled(callbacks.shouldCancel);
    FileTranscription transcription(model, language, request.options);
    double processedSeconds = 0.0;
    std::size_t emittedWords = 0;
    emitProgress(callbacks, TranscriptionStage::transcribing, 0.0, 0.0, duration);

    decoder.decode(request.input, std::nullopt,
                   [&](std::span<const float> pcm)
                   {
                       checkCancelled(callbacks.shouldCancel);
                       const auto readyWords = transcription.push(pcm);
                       emitWords(callbacks, readyWords);
                       emittedWords += readyWords.size();
                       processedSeconds += static_cast<double>(pcm.size()) / sampleRate;

                       std::optional<double> fraction;
                       const auto asrProgress = transcription.getProgress();
                       if (duration.has_value())
                           fraction = std::clamp(processedSeconds / *duration, 0.0, 1.0);
                       else if (std::isfinite(asrProgress) && asrProgress >= 0.0F)
                           fraction = std::clamp(static_cast<double>(asrProgress), 0.0, 1.0);

                       emitProgress(callbacks, TranscriptionStage::transcribing, fraction,
                                    processedSeconds, duration);
                   },
                   callbacks.shouldCancel);

    checkCancelled(callbacks.shouldCancel);
    auto result = transcription.finish();
    if (emittedWords < result.words.size())
    {
        const std::vector<Word> finalWords(result.words.begin() + static_cast<std::ptrdiff_t>(emittedWords),
                                           result.words.end());
        emitWords(callbacks, finalWords);
    }

    result.languageProbability = detection.has_value()
                                     ? std::optional<double>(detection->probability)
                                     : std::nullopt;
    checkCancelled(callbacks.shouldCancel);
    emitProgress(callbacks, TranscriptionStage::transcribing, 1.0, processedSeconds, duration);
    return result;
}
} // namespace desktop::asr
