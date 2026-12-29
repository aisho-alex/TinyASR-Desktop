#pragma once

#include "asr/FileTranscription.h"
#include "audio/AudioDecoder.h"

#include <functional>

namespace desktop::asr
{
struct FileTranscriptionRequest
{
    juce::File input;
    std::string language = "auto";
    TranscriptionOptions options;
};

enum class TranscriptionStage
{
    probing,
    detectingLanguage,
    transcribing
};

struct TranscriptionProgress
{
    TranscriptionStage stage = TranscriptionStage::probing;
    std::optional<double> fraction;
    double processedSeconds = 0.0;
    std::optional<double> totalSeconds;
};

struct FileTranscriptionCallbacks
{
    audio::CancellationCallback shouldCancel;
    std::function<void(const TranscriptionProgress&)> onProgress;
    std::function<void(const std::vector<Word>&)> onWords;
};

class FileTranscriptionRunner final
{
public:
    static TranscriptionResult run(const AsrModel& model, const audio::AudioDecoder& decoder,
                                   const FileTranscriptionRequest& request,
                                   FileTranscriptionCallbacks callbacks = {});
};
} // namespace desktop::asr
