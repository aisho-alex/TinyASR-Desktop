#pragma once

#include "asr/AsrTypes.h"

#include <juce_core/juce_core.h>

#include <optional>

struct sqlite3;
struct sqlite3_stmt;

namespace desktop::settings
{
struct AppSettings;
}

namespace desktop::history
{
enum class Source
{
    file,
    microphone
};

juce::String parametersToJson(const desktop::settings::AppSettings& settings);

struct Record
{
    std::int64_t id = 0;
    juce::Time created = juce::Time::getCurrentTime();
    asr::TranscriptionResult result;
    Source source = Source::file;
    juce::File sourceFile;
    juce::String sourceName;
    std::optional<double> durationSeconds;
    juce::String parametersJson;
};

struct Query
{
    juce::String search;
    std::optional<Source> source;
    juce::String language;
    std::optional<std::int64_t> fromMilliseconds;
    std::optional<std::int64_t> toMilliseconds;
    int limit = 500;
};

class Store final
{
public:
    explicit Store(juce::File databaseFile);
    ~Store();

    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;

    static juce::File defaultDatabaseFile();

    bool isAvailable() const noexcept;
    juce::String getError() const;

    std::optional<std::int64_t> add(const Record& record);
    std::vector<Record> query(const Query& query = {});
    std::vector<std::string> getLanguages();
    bool remove(std::int64_t id);
    bool clear();

private:
    sqlite3* database = nullptr;
    juce::String initializationError;
    juce::String error;
};
} // namespace desktop::history
