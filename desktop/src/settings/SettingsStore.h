#pragma once

#include "asr/AsrModel.h"

#include <juce_data_structures/juce_data_structures.h>

namespace desktop::settings
{
struct AppSettings
{
    std::uint32_t beam = 4;
    std::uint32_t threads = asr::AsrModelSettings::defaultThreadCount();
    bool paragraphs = true;
    juce::String title;
    juce::String description;
    juce::String caption;
    float contextScore = 1.5F;
};

class Store final
{
public:
    Store();

    AppSettings load() const;
    bool save(const AppSettings& settings);

    juce::String getValue(const juce::String& key, const juce::String& fallback = {}) const;
    int getIntValue(const juce::String& key, int fallback) const;
    void setValue(const juce::String& key, const juce::String& value);
    void setValue(const juce::String& key, int value);
    bool saveNow();

    juce::File getFile() const;
    bool isValid() const;

private:
    std::unique_ptr<juce::PropertiesFile> properties;
};
} // namespace desktop::settings
