#pragma once

#include "asr/ResourceResolver.h"

#include <tinyasr.h>

#include <memory>

namespace desktop::asr
{
struct AsrModelSettings
{
    std::uint32_t threads = defaultThreadCount();
    bool paragraphs = true;

    static std::uint32_t defaultThreadCount() noexcept;
};

class FileTranscription;
class StreamingSession;

class AsrModel final
{
public:
    static constexpr std::uint32_t expectedApiVersion = 10;

    explicit AsrModel(ModelResources resources, AsrModelSettings settings = {});
    explicit AsrModel(AsrModelSettings settings = {});

    AsrModel(const AsrModel&) = delete;
    AsrModel& operator=(const AsrModel&) = delete;
    AsrModel(AsrModel&&) = delete;
    AsrModel& operator=(AsrModel&&) = delete;

    const std::vector<std::string>& getLanguages() const noexcept;
    const ModelResources& getResources() const noexcept;
    std::uint32_t getThreadCount() const noexcept;
    std::uint32_t getChunkMilliseconds() const noexcept;

private:
    struct Deleter
    {
        void operator()(::tinyasr_models* value) const noexcept;
    };

    ::tinyasr_models* nativeHandle() const noexcept;

    ModelResources resources;
    std::uint32_t threadCount = 1;
    std::unique_ptr<::tinyasr_models, Deleter> handle;
    std::vector<std::string> languages;

    friend class FileTranscription;
    friend class StreamingSession;
};
} // namespace desktop::asr
