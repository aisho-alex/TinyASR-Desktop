#include "settings/SettingsStore.h"

#include <algorithm>
#include <cmath>

namespace desktop::settings
{
namespace
{
std::uint32_t boundedUInt(int value, std::uint32_t fallback, std::uint32_t minimum, std::uint32_t maximum)
{
    if (value < static_cast<int>(minimum) || value > static_cast<int>(maximum))
        return fallback;
    return static_cast<std::uint32_t>(value);
}

juce::String boundedText(const juce::String& value, int maximumLength)
{
    return value.substring(0, maximumLength);
}
} // namespace

Store::Store()
{
    const auto overridePath = juce::SystemStats::getEnvironmentVariable("TINYASR_SETTINGS_FILE", {});
#if JUCE_WINDOWS
    const auto defaultFile = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                 .getChildFile("TinyASR/settings.properties");
#else
    const auto defaultFile = juce::File::getSpecialLocation(juce::File::userHomeDirectory)
                                 .getChildFile(".config/TinyASR/settings.properties");
#endif
    const auto file = overridePath.isNotEmpty()
                          ? juce::File::getCurrentWorkingDirectory().getChildFile(overridePath)
                          : defaultFile;
    file.getParentDirectory().createDirectory();

    juce::PropertiesFile::Options options;
    options.applicationName = "TinyASR";
    options.filenameSuffix = "properties";
    options.millisecondsBeforeSaving = 300;
    options.storageFormat = juce::PropertiesFile::storeAsXML;
    properties = std::make_unique<juce::PropertiesFile>(file, options);
}

AppSettings Store::load() const
{
    AppSettings settings;
    settings.beam = boundedUInt(properties->getIntValue("asr.beam", 4), 4, 1, 32);
    settings.threads = boundedUInt(properties->getIntValue("asr.threads", static_cast<int>(settings.threads)),
                                   settings.threads, 1, 64);
    settings.paragraphs = properties->getBoolValue("asr.paragraphs", true);
    settings.title = boundedText(properties->getValue("context.title"), 256);
    settings.description = boundedText(properties->getValue("context.description"), 2'000);
    settings.caption = boundedText(properties->getValue("context.caption"), 1'000);

    const auto score = properties->getDoubleValue("context.score", 1.5);
    if (std::isfinite(score) && score >= 0.0 && score <= 10.0)
        settings.contextScore = static_cast<float>(score);
    return settings;
}

bool Store::save(const AppSettings& settings)
{
    properties->setValue("asr.beam", static_cast<int>(std::clamp<std::uint32_t>(settings.beam, 1, 32)));
    properties->setValue("asr.threads", static_cast<int>(std::clamp<std::uint32_t>(settings.threads, 1, 64)));
    properties->setValue("asr.paragraphs", settings.paragraphs);
    properties->setValue("context.title", boundedText(settings.title, 256));
    properties->setValue("context.description", boundedText(settings.description, 2'000));
    properties->setValue("context.caption", boundedText(settings.caption, 1'000));
    const auto score = std::isfinite(settings.contextScore) ? juce::jlimit(0.0F, 10.0F, settings.contextScore) : 1.5F;
    properties->setValue("context.score", score);
    return saveNow();
}

juce::String Store::getValue(const juce::String& key, const juce::String& fallback) const
{
    return properties->getValue(key, fallback);
}

int Store::getIntValue(const juce::String& key, int fallback) const
{
    return properties->getIntValue(key, fallback);
}

void Store::setValue(const juce::String& key, const juce::String& value)
{
    properties->setValue(key, value);
}

void Store::setValue(const juce::String& key, int value)
{
    properties->setValue(key, value);
}

bool Store::saveNow()
{
    return properties->saveIfNeeded();
}

juce::File Store::getFile() const
{
    return properties->getFile();
}

bool Store::isValid() const
{
    return properties->isValidFile();
}
} // namespace desktop::settings
