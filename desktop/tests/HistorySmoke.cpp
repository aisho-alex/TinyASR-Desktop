#include "history/HistoryStore.h"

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
} // namespace

int main(int argc, char** argv)
{
    try
    {
        const auto database = juce::File::getCurrentWorkingDirectory().getChildFile(
            argc > 1 ? argv[1] : "/tmp/opencode/tinyasr-history-smoke.sqlite3");
        removeDatabase(database);

        std::int64_t russianId = 0;
        {
            Store store(database);
            require(store.isAvailable(), store.getError().toRawUTF8());
            auto russian = makeRecord(Source::file, "ru", "Проверка", "русский.wav", 1'700'000'000'000);
            auto english = makeRecord(Source::microphone, "en", "Hello", "Microphone", 1'700'000'001'000);
            russianId = *store.add(russian);
            require(store.add(english).has_value(), "Не удалось добавить микрофонную запись");
            require(store.query().size() == 2, "Неверное число записей после добавления");
            require(store.getLanguages().size() == 2, "Фильтр языков не получил значения");
        }

        {
            Store store(database);
            require(store.isAvailable(), store.getError().toRawUTF8());
            require(store.query().size() == 2, "Записи не пережили перезапуск");

            Query search;
            search.search = "русский";
            require(store.query(search).size() == 1, "Поиск по имени/тексту не работает");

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
            require(store.query(future).size() == 0, "Фильтр даты не работает");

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

        removeDatabase(database);
        removeDatabase(corrupted);
        std::cout << "PASS: SQLite persistence, migration, search, filters, delete, clear and corrupted DB handling\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
