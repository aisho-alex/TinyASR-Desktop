#include "asr/StreamingSession.h"

#include "asr/AsrJson.h"

#include <array>
#include <cmath>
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

void StreamingSession::Deleter::operator()(::tinyasr_session* value) const noexcept
{
    ::tinyasr_session_free(value);
}

StreamingSession::StreamingSession(const AsrModel& model, std::string selectedLanguage,
                                   StreamingOptions options, double (*clock)(void))
    : language(std::move(selectedLanguage))
{
    if (language.empty())
        throw AsrError("Для потокового распознавания необходимо выбрать один язык");
    if (options.beam == 0)
        throw AsrError("Ширина beam search должна быть положительной");
    if (! std::isfinite(options.contextScore))
        throw AsrError("Context score должен быть конечным числом");

    std::array<char, 2048> error {};
    handle.reset(::tinyasr_session_new(model.nativeHandle(), language.c_str(), clock, options.beam,
                                       options.lowCpu ? 1 : 0, error.data(), error.size()));
    if (handle == nullptr)
        throw AsrError(apiError("Не удалось создать потоковую сессию", error));

    if (const auto* canonicalLanguage = ::tinyasr_session_lang(handle.get()))
        language = canonicalLanguage;

    if (! options.title.empty() || ! options.description.empty() || ! options.caption.empty())
    {
        ::tinyasr_session_set_context(handle.get(), nullable(options.title), nullable(options.description),
                                      nullable(options.caption), options.contextScore);
    }
}

std::vector<StreamingEvent> StreamingSession::push(std::span<const float> pcm)
{
    if (finished)
        throw AsrError("Нельзя передавать PCM после завершения потоковой сессии");
    if (pcm.empty())
        return {};
    if (pcm.data() == nullptr)
        throw AsrError("Передан пустой указатель на PCM");

    return parseStreamingEventsJson(::tinyasr_session_push(handle.get(), pcm.data(), pcm.size()));
}

std::vector<StreamingEvent> StreamingSession::finish()
{
    if (finished)
        throw AsrError("Потоковая сессия уже завершена");

    const auto* json = ::tinyasr_session_finish(handle.get());
    finished = true;
    return parseStreamingEventsJson(json);
}

const std::string& StreamingSession::getLanguage() const noexcept
{
    return language;
}
} // namespace desktop::asr
