#include "asr/StreamingResultAccumulator.h"

#include <utility>

namespace desktop::asr
{
void StreamingResultAccumulator::apply(const StreamingEvent& event)
{
    switch (event.type)
    {
        case StreamingEvent::Type::commit:
            committedWords.insert(committedWords.end(), event.words.begin(), event.words.end());
            partialWords.clear();
            break;
        case StreamingEvent::Type::replace:
            committedWords = event.words;
            partialWords.clear();
            break;
        case StreamingEvent::Type::partial:
            partialWords = event.open;
            partialWords.insert(partialWords.end(), event.tail.begin(), event.tail.end());
            break;
        case StreamingEvent::Type::endOfTurn:
        case StreamingEvent::Type::unknown:
            break;
    }
}

void StreamingResultAccumulator::apply(const std::vector<StreamingEvent>& events)
{
    for (const auto& event : events)
        apply(event);
}

const std::vector<Word>& StreamingResultAccumulator::getCommittedWords() const noexcept
{
    return committedWords;
}

const std::vector<Word>& StreamingResultAccumulator::getPartialWords() const noexcept
{
    return partialWords;
}

TranscriptionResult StreamingResultAccumulator::finish(std::string language,
                                                       std::optional<double> languageProbability)
{
    partialWords.clear();
    TranscriptionResult result;
    result.language = std::move(language);
    result.languageProbability = languageProbability;
    result.words = committedWords;
    result.rebuildText();
    return result;
}
} // namespace desktop::asr
