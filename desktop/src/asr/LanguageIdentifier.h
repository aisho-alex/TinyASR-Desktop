#pragma once

#include "asr/ResourceResolver.h"

#include <tinylid.h>

#include <memory>
#include <span>

namespace desktop::asr
{
class LanguageIdentifier final
{
public:
    explicit LanguageIdentifier(ModelResources resources, std::uint32_t threads = 1);

    LanguageIdentifier(const LanguageIdentifier&) = delete;
    LanguageIdentifier& operator=(const LanguageIdentifier&) = delete;

    LanguageDetection detect(std::span<const float> pcm, const std::vector<std::string>& candidates) const;

private:
    struct Deleter
    {
        void operator()(::TinylidModel* value) const noexcept;
    };

    ModelResources resources;
    std::unique_ptr<::TinylidModel, Deleter> handle;
};
} // namespace desktop::asr
