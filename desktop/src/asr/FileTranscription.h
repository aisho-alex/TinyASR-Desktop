#pragma once

#include "asr/AsrModel.h"

#include <span>

namespace desktop::asr
{
struct TranscriptionOptions
{
    std::uint32_t beam = 4;
    std::string title;
    std::string description;
    std::string caption;
    float contextScore = 1.5F;
};

class FileTranscription final
{
public:
    FileTranscription(const AsrModel& model, std::string language, TranscriptionOptions options = {});

    FileTranscription(const FileTranscription&) = delete;
    FileTranscription& operator=(const FileTranscription&) = delete;

    std::vector<Word> push(std::span<const float> pcm);
    TranscriptionResult finish();

    float getProgress() const noexcept;
    float getPositionSeconds() const noexcept;

private:
    struct Deleter
    {
        void operator()(::tinyasr_file* value) const noexcept;
    };

    std::vector<Word> drainReadyWords();

    std::unique_ptr<::tinyasr_file, Deleter> handle;
    std::string language;
    std::vector<Word> words;
    bool finished = false;
};
} // namespace desktop::asr
