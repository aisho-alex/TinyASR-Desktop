#pragma once

#include "asr/AsrTypes.h"

namespace desktop::asr
{
class StreamingResultAccumulator final
{
public:
    void apply(const StreamingEvent& event);
    void apply(const std::vector<StreamingEvent>& events);

    const std::vector<Word>& getCommittedWords() const noexcept;
    const std::vector<Word>& getPartialWords() const noexcept;
    TranscriptionResult finish(std::string language, std::optional<double> languageProbability = std::nullopt);

private:
    std::vector<Word> committedWords;
    std::vector<Word> partialWords;
};
} // namespace desktop::asr
