#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace desktop::asr
{
inline constexpr std::uint32_t sampleRate = 16'000;
inline constexpr std::size_t languageDetectionSamples = 30 * sampleRate;

class AsrError final : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

class OperationCancelled final : public std::runtime_error
{
public:
    OperationCancelled()
        : std::runtime_error("Операция отменена")
    {
    }
};

class SpeechNotFoundError final : public std::runtime_error
{
public:
    SpeechNotFoundError()
        : std::runtime_error("Речь не обнаружена; выберите язык вручную")
    {
    }
};

struct Word
{
    std::string text;
    double start = 0.0;
    double end = 0.0;
    bool join = false;
    bool hasJoin = false;
};

struct TranscriptionResult
{
    std::string language;
    std::optional<double> languageProbability;
    std::vector<Word> words;
    std::string text;

    void rebuildText();
    juce::var toVar() const;
    std::string toJson(bool formatted = true) const;
};

struct LanguageDetection
{
    std::string language;
    double probability = 0.0;
};

struct StreamingEvent
{
    enum class Type
    {
        commit,
        replace,
        partial,
        endOfTurn,
        unknown
    };

    Type type = Type::unknown;
    std::vector<Word> words;
    std::vector<Word> open;
    std::vector<Word> tail;
    std::optional<double> at;
    std::optional<double> probability;
};

std::string wordsToText(const std::vector<Word>& words);
juce::var wordToVar(const Word& word);
} // namespace desktop::asr
