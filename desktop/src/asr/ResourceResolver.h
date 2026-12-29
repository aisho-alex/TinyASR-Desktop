#pragma once

#include "asr/AsrTypes.h"

namespace desktop::asr
{
struct ModelResources
{
    juce::File model;
    juce::File vad;
    juce::File paragraphs;
    juce::File languageIdentifier;

    void validate(bool requireParagraphs, bool requireLanguageIdentifier) const;
};

class ResourceResolver
{
public:
    static ModelResources fromDirectory(const juce::File& directory);
    static ModelResources resolve();
    static ModelResources resolveForExecutable(const juce::File& executable);
};
} // namespace desktop::asr
