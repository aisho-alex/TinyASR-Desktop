#include "asr/FileTranscription.h"

#include "asr/AsrJson.h"

#include <array>
#include <cmath>
#include <iterator>
#include <utility>

namespace desktop::asr
{
namespace
{
std::string apiError(const std::string& prefix, const std::array<char, 2048>& buffer)
{
    const auto details = juce::String::fromUTF8(buffer.data()).trim();
    return prefix + (details.isNotEmpty() ? ": " + details.toStdString() : "");
}

const char* nullable(const std::string& value) noexcept
{
    return value.empty() ? nullptr : value.c_str();
}
} // namespace

void FileTranscription::Deleter::operator()(::tinyasr_file* value) const noexcept
{
    ::tinyasr_file_free(value);
}

FileTranscription::FileTranscription(const AsrModel& model, std::string selectedLanguage,
                                     TranscriptionOptions options)
    : language(std::move(selectedLanguage))
{
    if (language.empty())
        throw AsrError("Для транскрибации необходимо выбрать один язык");
    if (options.beam == 0)
        throw AsrError("Ширина beam search должна быть положительной");
    if (! std::isfinite(options.contextScore))
        throw AsrError("Context score должен быть конечным числом");

    std::array<char, 2048> error {};
    handle.reset(::tinyasr_file_new(model.nativeHandle(), language.c_str(), options.beam,
                                    error.data(), error.size()));
    if (handle == nullptr)
        throw AsrError(apiError("Не удалось создать транскрибацию", error));

    if (const auto* canonicalLanguage = ::tinyasr_file_lang(handle.get()))
        language = canonicalLanguage;

    if (! options.title.empty() || ! options.description.empty() || ! options.caption.empty())
    {
        ::tinyasr_file_set_context(handle.get(), nullable(options.title), nullable(options.description),
                                   nullable(options.caption), options.contextScore);
    }
}

std::vector<Word> FileTranscription::push(std::span<const float> pcm)
{
    if (finished)
        throw AsrError("Нельзя передавать PCM после завершения транскрибации");
    if (pcm.empty())
        return {};
    if (pcm.data() == nullptr)
        throw AsrError("Передан пустой указатель на PCM");

    ::tinyasr_file_push(handle.get(), pcm.data(), pcm.size());
    return drainReadyWords();
}

TranscriptionResult FileTranscription::finish()
{
    if (finished)
        throw AsrError("Транскрибация уже завершена");

    ::tinyasr_file_finish(handle.get());
    finished = true;
    drainReadyWords();

    TranscriptionResult result;
    result.language = language;
    result.words = words;
    result.rebuildText();
    return result;
}

float FileTranscription::getProgress() const noexcept
{
    return ::tinyasr_file_progress(handle.get());
}

float FileTranscription::getPositionSeconds() const noexcept
{
    return ::tinyasr_file_position(handle.get());
}

std::vector<Word> FileTranscription::drainReadyWords()
{
    std::vector<Word> ready;

    while (const auto* json = ::tinyasr_file_next(handle.get()))
    {
        auto batch = parseWordsJson(json);
        ready.insert(ready.end(), batch.begin(), batch.end());
        words.insert(words.end(), std::make_move_iterator(batch.begin()), std::make_move_iterator(batch.end()));
    }

    return ready;
}
} // namespace desktop::asr
