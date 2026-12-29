#include "asr/AsrModel.h"

#include <algorithm>
#include <array>
#include <thread>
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
} // namespace

std::uint32_t AsrModelSettings::defaultThreadCount() noexcept
{
    return std::max(1U, std::min(4U, std::thread::hardware_concurrency()));
}

void AsrModel::Deleter::operator()(::tinyasr_models* value) const noexcept
{
    ::tinyasr_free(value);
}

AsrModel::AsrModel(AsrModelSettings settings)
    : AsrModel(ResourceResolver::resolve(), settings)
{
}

AsrModel::AsrModel(ModelResources resourcePaths, AsrModelSettings settings)
    : resources(std::move(resourcePaths)), threadCount(settings.threads)
{
    if (::tinyasr_version() != expectedApiVersion)
    {
        throw AsrError("Несовместимая версия TinyASR API: ожидается "
                       + std::to_string(expectedApiVersion) + ", загружена "
                       + std::to_string(::tinyasr_version()));
    }
    if (settings.threads == 0)
        throw AsrError("Число потоков TinyASR должно быть положительным");

    resources.validate(settings.paragraphs, false);

    std::array<char, 2048> error {};
    const auto modelPath = resources.model.getFullPathName().toUTF8();
    const auto vadPath = resources.vad.getFullPathName().toUTF8();
    handle.reset(::tinyasr_load_file(modelPath.getAddress(), vadPath.getAddress(), error.data(), error.size()));
    if (handle == nullptr)
        throw AsrError(apiError("Не удалось загрузить модель TinyASR", error));

    if (settings.paragraphs)
    {
        error.fill(0);
        const auto paragraphsPath = resources.paragraphs.getFullPathName().toUTF8();
        if (::tinyasr_set_para_file(handle.get(), paragraphsPath.getAddress(), error.data(), error.size()) == 0)
            throw AsrError(apiError("Не удалось загрузить tinypar", error));
    }

    ::tinyasr_set_threads(handle.get(), settings.threads);

    const auto count = ::tinyasr_lang_count(handle.get());
    languages.reserve(count);
    for (std::uint32_t index = 0; index < count; ++index)
    {
        if (const auto* language = ::tinyasr_lang(handle.get(), index))
            languages.emplace_back(language);
    }
    if (languages.empty())
        throw AsrError("Загруженная модель TinyASR не содержит языков");
}

const std::vector<std::string>& AsrModel::getLanguages() const noexcept
{
    return languages;
}

const ModelResources& AsrModel::getResources() const noexcept
{
    return resources;
}

std::uint32_t AsrModel::getThreadCount() const noexcept
{
    return threadCount;
}

std::uint32_t AsrModel::getChunkMilliseconds() const noexcept
{
    return ::tinyasr_chunk_ms(handle.get());
}

::tinyasr_models* AsrModel::nativeHandle() const noexcept
{
    return handle.get();
}
} // namespace desktop::asr
