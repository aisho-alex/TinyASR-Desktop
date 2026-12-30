#include "history/HistoryStore.h"
#include "settings/SettingsStore.h"
#include "TestUtilities.h"

#include <sqlite3.h>

#include <cmath>
#include <iostream>

namespace
{
using namespace desktop::history;

void require(bool condition, const char* message)
{
    if (! condition)
        throw std::runtime_error(message);
}

Record makeRecord(Source source, const juce::String& language, const juce::String& text,
                  const juce::String& name, std::int64_t created)
{
    Record record;
    record.source = source;
    record.sourceName = name;
    record.sourceFile = source == Source::file ? juce::File("/tmp/" + name) : juce::File();
    record.created = juce::Time(created);
    record.durationSeconds = 1.25;
    record.parametersJson = "{\"beam\":4,\"threads\":4,\"paragraphs\":true}";
    record.result.language = language.toStdString();
    record.result.languageProbability = 0.9;
    record.result.words.push_back({ text.toStdString(), 0.1, 0.5, true, true });
    record.result.rebuildText();
    return record;
}

void removeDatabase(const juce::File& file)
{
    file.deleteFile();
    juce::File(file.getFullPathName() + "-wal").deleteFile();
    juce::File(file.getFullPathName() + "-shm").deleteFile();
}

int schemaVersion(const juce::File& file)
{
    sqlite3* database = nullptr;
    require(sqlite3_open(file.getFullPathName().toRawUTF8(), &database) == SQLITE_OK,
            "Не удалось открыть test database");
    sqlite3_stmt* statement = nullptr;
    require(sqlite3_prepare_v2(database, "PRAGMA user_version", -1, &statement, nullptr) == SQLITE_OK,
            "Не удалось подготовить PRAGMA user_version");
    require(sqlite3_step(statement) == SQLITE_ROW, "PRAGMA user_version не вернул строку");
    const auto version = sqlite3_column_int(statement, 0);
    sqlite3_finalize(statement);
    sqlite3_close(database);
    return version;
}
} // namespace

int main(int argc, char** argv)
{
#if JUCE_WINDOWS
    desktop::tests::ConsoleArguments consoleArguments;
    argc = consoleArguments.count();
    argv = consoleArguments.argv();
#endif
    try
    {
        desktop::settings::AppSettings actualSettings;
        actualSettings.beam = 2;
        actualSettings.threads = 3;
        actualSettings.paragraphs = false;
        actualSettings.contextScore = 2.25F;
        actualSettings.title = juce::String(u8"Название");
        actualSettings.description = "description";
        actualSettings.caption = "caption";
        const auto parameters = juce::JSON::parse(parametersToJson(actualSettings));
        require(static_cast<int>(parameters.getProperty("beam", 0)) == 2
                    && static_cast<int>(parameters.getProperty("threads", 0)) == 3
                    && ! static_cast<bool>(parameters.getProperty("paragraphs", true))
                    && std::abs(static_cast<double>(parameters.getProperty("context_score", 0.0)) - 2.25) < 1.0e-6
                    && parameters.getProperty("title", {}).toString() == actualSettings.title
                    && parameters.getProperty("description", {}).toString() == actualSettings.description
                    && parameters.getProperty("caption", {}).toString() == actualSettings.caption,
                "Фактические ASR-настройки не сохраняются в parameters_json");

        const auto database = juce::File::getCurrentWorkingDirectory().getChildFile(
            argc > 1 ? argv[1] : "/tmp/opencode/tinyasr-history-smoke.sqlite3");
        removeDatabase(database);

        std::int64_t russianId = 0;
        {
            Store store(database);
            require(store.isAvailable(), store.getError().toRawUTF8());
            auto russian = makeRecord(Source::file, "ru", "Проверка", "русский.wav", 1'700'000'000'000);
            auto english = makeRecord(Source::microphone, "en", "Hello", "Microphone", 1'700'000'001'000);
            english.durationSeconds.reset();
            english.result.languageProbability.reset();
            russianId = *store.add(russian);
            require(store.add(english).has_value(), "Не удалось добавить микрофонную запись");
            require(store.query().size() == 2, "Неверное число записей после добавления");
            require(store.getLanguages().size() == 2, "Фильтр языков не получил значения");
        }
        require(schemaVersion(database) == 1, "Миграция не установила user_version=1");

        {
            Store store(database);
            require(store.isAvailable(), store.getError().toRawUTF8());
            const auto persisted = store.query();
            require(persisted.size() == 2, "Записи не пережили перезапуск");
            require(persisted.front().source == Source::microphone, "Сортировка по дате не работает");
            require(! persisted.front().durationSeconds.has_value()
                        && ! persisted.front().result.languageProbability.has_value(),
                    "NULL-метаданные не сохранились");

            Query search;
            search.search = "русский";
            require(store.query(search).size() == 1, "Поиск по имени/тексту не работает");
            search.search = "%";
            require(store.query(search).empty(), "Wildcard % не экранируется в поиске");
            search.search = "_";
            require(store.query(search).empty(), "Wildcard _ не экранируется в поиске");
            search.search = "Проверка";
            require(store.query(search).size() == 1, "Поиск по русскому тексту не работает");

            Query microphone;
            microphone.source = Source::microphone;
            require(store.query(microphone).size() == 1, "Фильтр источника не работает");

            Query language;
            language.language = "ru";
            const auto russian = store.query(language);
            require(russian.size() == 1, "Фильтр языка не работает");
            require(russian.front().parametersJson.contains("threads"), "Параметры не сохранились");
            require(russian.front().result.words.front().hasJoin, "Флаг join не сохранился");

            Query future;
            future.fromMilliseconds = 1'800'000'000'000;
            require(store.query(future).empty(), "Фильтр даты не работает");
            Query period;
            period.fromMilliseconds = 1'700'000'000'000;
            period.toMilliseconds = 1'700'000'001'000;
            require(store.query(period).size() == 1
                        && store.query(period).front().result.language == "ru",
                    "Полуоткрытый период дат работает неверно");
            Query limited;
            limited.limit = 0;
            require(store.query(limited).size() == 1, "LIMIT не ограничен безопасным диапазоном");

            require(! store.remove(-1), "Удаление несуществующей записи должно возвращать false");
            require(store.remove(russianId), "Удаление записи не работает");
            require(store.query().size() == 1, "Неверное число записей после удаления");
            require(store.clear(), "Очистка истории не работает");
            require(store.query().empty(), "История не пуста после очистки");
        }

        const auto corrupted = juce::File(database.getFullPathName() + "-corrupted");
        corrupted.replaceWithText("not a sqlite database");
        Store unavailable(corrupted);
        require(! unavailable.isAvailable(), "Повреждённая БД не должна открываться");
        require(unavailable.query().empty(), "Запрос к повреждённой БД должен быть безопасным");
        require(! unavailable.clear(), "Очистка повреждённой БД должна безопасно завершаться ошибкой");

        const auto future = juce::File(database.getFullPathName() + "-future");
        sqlite3* futureDatabase = nullptr;
        require(sqlite3_open(future.getFullPathName().toRawUTF8(), &futureDatabase) == SQLITE_OK,
                "Не удалось создать future-version database");
        require(sqlite3_exec(futureDatabase, "PRAGMA user_version=2", nullptr, nullptr, nullptr) == SQLITE_OK,
                "Не удалось установить future schema version");
        sqlite3_close(futureDatabase);
        Store unsupported(future);
        require(! unsupported.isAvailable(), "БД более новой версии не должна изменяться");

        removeDatabase(database);
        removeDatabase(corrupted);
        removeDatabase(future);
        std::cout << "PASS: SQLite migration/restart, NULL metadata, escaped search, filters, delete/clear and invalid DB handling\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
