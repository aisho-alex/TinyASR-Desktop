#include "asr/LanguageIdentifier.h"

#include <algorithm>
#include <array>
#include <utility>

namespace desktop::asr
{
namespace
{
std::vector<std::uint8_t> readBytes(const juce::File& file, const juce::String& description)
{
    juce::MemoryBlock data;
    if (! file.loadFileAsData(data) || data.isEmpty())
        throw AsrError("Не удалось прочитать " + description.toStdString() + ": "
                       + file.getFullPathName().toStdString());

    const auto* begin = static_cast<const std::uint8_t*>(data.getData());
    return { begin, begin + data.getSize() };
}
} // namespace

void LanguageIdentifier::Deleter::operator()(::TinylidModel* value) const noexcept
{
    ::tinylid_free(value);
}

LanguageIdentifier::LanguageIdentifier(ModelResources resourcePaths, std::uint32_t threads)
    : resources(std::move(resourcePaths))
{
    if (threads == 0)
        throw AsrError("Число потоков tinylid должно быть положительным");

    resources.validate(false, true);
    const auto modelBytes = readBytes(resources.languageIdentifier, "tinylid");
    handle.reset(::tinylid_load(modelBytes.data(), modelBytes.size()));
    if (handle == nullptr)
        throw AsrError("Не удалось загрузить tinylid.bin: файл повреждён или имеет неподдерживаемый формат");

    const auto vadBytes = readBytes(resources.vad, "Silero VAD");
    if (::tinylid_set_vad(handle.get(), vadBytes.data(), vadBytes.size()) != 0)
        throw AsrError("Не удалось передать Silero VAD в tinylid");

    ::tinylid_set_threads(handle.get(), threads);
}

LanguageDetection LanguageIdentifier::detect(std::span<const float> pcm,
                                             const std::vector<std::string>& candidates) const
{
    if (pcm.empty())
        throw AsrError("Аудиодорожка пуста: невозможно определить язык");
    if (pcm.data() == nullptr)
        throw AsrError("Передан пустой указатель на PCM");
    if (candidates.empty())
        throw AsrError("Список языков для автоопределения пуст");

    std::string candidateList;
    for (const auto& candidate : candidates)
    {
        if (! candidateList.empty())
            candidateList += ',';
        candidateList += candidate;
    }

    const auto sampleCount = std::min(pcm.size(), languageDetectionSamples);
    std::array<char, 32> language {};
    float probability = 0.0F;
    const auto status = ::tinylid_detect(handle.get(), pcm.data(), sampleCount, candidateList.c_str(),
                                         language.data(), language.size(), &probability);
    if (status == 0)
        throw AsrError("Речь не обнаружена; выберите язык вручную");
    if (status != 1)
        throw AsrError("tinylid не смог определить язык: некорректные аргументы или языки модели");

    return { language.data(), probability };
}
} // namespace desktop::asr
