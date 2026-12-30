#include "history/HistoryStore.h"

#include "asr/AsrJson.h"
#include "settings/SettingsStore.h"

#include <sqlite3.h>

#include <algorithm>
#include <stdexcept>

namespace desktop::history
{
juce::String parametersToJson(const desktop::settings::AppSettings& settings)
{
    juce::DynamicObject::Ptr parameters = new juce::DynamicObject();
    parameters->setProperty("beam", static_cast<int>(settings.beam));
    parameters->setProperty("threads", static_cast<int>(settings.threads));
    parameters->setProperty("paragraphs", settings.paragraphs);
    parameters->setProperty("context_score", settings.contextScore);
    parameters->setProperty("title", settings.title);
    parameters->setProperty("description", settings.description);
    parameters->setProperty("caption", settings.caption);
    return juce::JSON::toString(juce::var(parameters.get()), true);
}

namespace
{
class Statement final
{
public:
    Statement(sqlite3* database, const std::string& sql)
        : database(database)
    {
        if (sqlite3_prepare_v2(database, sql.c_str(), static_cast<int>(sql.size()), &statement, nullptr) != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(database));
    }

    ~Statement()
    {
        sqlite3_finalize(statement);
    }

    void bind(int index, const juce::String& value)
    {
        const auto utf8 = value.toUTF8();
        if (sqlite3_bind_text(statement, index, utf8.getAddress(), static_cast<int>(value.getNumBytesAsUTF8()), SQLITE_TRANSIENT) != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(database));
    }

    void bind(int index, std::int64_t value)
    {
        if (sqlite3_bind_int64(statement, index, value) != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(database));
    }

    void bind(int index, double value)
    {
        if (sqlite3_bind_double(statement, index, value) != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(database));
    }

    void bindNull(int index)
    {
        if (sqlite3_bind_null(statement, index) != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(database));
    }

    bool step()
    {
        const auto result = sqlite3_step(statement);
        if (result == SQLITE_ROW)
            return true;
        if (result == SQLITE_DONE)
            return false;
        throw std::runtime_error(sqlite3_errmsg(database));
    }

    sqlite3_stmt* get() const noexcept
    {
        return statement;
    }

private:
    sqlite3* database = nullptr;
    sqlite3_stmt* statement = nullptr;
};

class Transaction final
{
public:
    explicit Transaction(sqlite3* database)
        : database(database)
    {
        if (sqlite3_exec(database, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(database));
    }

    ~Transaction()
    {
        if (active)
            sqlite3_exec(database, "ROLLBACK", nullptr, nullptr, nullptr);
    }

    void commit()
    {
        if (sqlite3_exec(database, "COMMIT", nullptr, nullptr, nullptr) != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(database));
        active = false;
    }

private:
    sqlite3* database = nullptr;
    bool active = true;
};

void execute(sqlite3* database, const char* sql)
{
    char* message = nullptr;
    if (sqlite3_exec(database, sql, nullptr, nullptr, &message) != SQLITE_OK)
    {
        const std::string error = message != nullptr ? message : sqlite3_errmsg(database);
        sqlite3_free(message);
        throw std::runtime_error(error);
    }
}

juce::String columnText(sqlite3_stmt* statement, int column)
{
    const auto* text = sqlite3_column_text(statement, column);
    return text != nullptr ? juce::String::fromUTF8(reinterpret_cast<const char*>(text)) : juce::String();
}

std::optional<double> columnDouble(sqlite3_stmt* statement, int column)
{
    if (sqlite3_column_type(statement, column) == SQLITE_NULL)
        return std::nullopt;
    return sqlite3_column_double(statement, column);
}

juce::String sourceName(Source source)
{
    return source == Source::file ? "file" : "microphone";
}

Source parseSource(const juce::String& source)
{
    if (source == "microphone")
        return Source::microphone;
    if (source == "file")
        return Source::file;
    throw std::runtime_error("Неизвестный источник записи истории");
}

juce::String escapeLike(juce::String value)
{
    return value.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_");
}
} // namespace

Store::Store(juce::File databaseFile)
{
    try
    {
        const auto directoryResult = databaseFile.getParentDirectory().createDirectory();
        if (directoryResult.failed())
            throw std::runtime_error(directoryResult.getErrorMessage().toStdString());

        const auto path = databaseFile.getFullPathName().toUTF8();
        if (sqlite3_open_v2(path.getAddress(), &database,
                            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOMUTEX, nullptr) != SQLITE_OK)
        {
            if (database != nullptr)
                throw std::runtime_error(sqlite3_errmsg(database));
            throw std::runtime_error("Не удалось выделить память для SQLite");
        }

        execute(database, "PRAGMA foreign_keys=ON");
        execute(database, "PRAGMA journal_mode=WAL");
        execute(database, "PRAGMA synchronous=NORMAL");

        int version = 0;
        {
            Statement versionStatement(database, "PRAGMA user_version");
            if (! versionStatement.step())
                throw std::runtime_error("Не удалось прочитать версию схемы истории");
            version = sqlite3_column_int(versionStatement.get(), 0);
        }
        if (version > 1)
            throw std::runtime_error("Версия базы истории новее поддерживаемой: " + std::to_string(version));

        if (version == 0)
        {
            Transaction transaction(database);
            execute(database,
                    "CREATE TABLE IF NOT EXISTS transcriptions ("
                    "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                    "created_at_ms INTEGER NOT NULL,"
                    "source TEXT NOT NULL CHECK(source IN ('file','microphone')),"
                    "name TEXT NOT NULL,"
                    "path TEXT NOT NULL DEFAULT '',"
                    "language TEXT NOT NULL,"
                    "language_probability REAL,"
                    "duration_seconds REAL,"
                    "parameters_json TEXT NOT NULL,"
                    "text TEXT NOT NULL,"
                    "result_json TEXT NOT NULL)");
            execute(database,
                    "CREATE INDEX IF NOT EXISTS idx_transcriptions_created "
                    "ON transcriptions(created_at_ms DESC)");
            execute(database,
                    "CREATE INDEX IF NOT EXISTS idx_transcriptions_filters "
                    "ON transcriptions(source,language)");
            execute(database, "PRAGMA user_version=1");
            transaction.commit();
        }
    }
    catch (const std::exception& exception)
    {
        error = juce::String::fromUTF8(exception.what());
        initializationError = error;
        if (database != nullptr)
        {
            sqlite3_close_v2(database);
            database = nullptr;
        }
    }
}

Store::~Store()
{
    if (database != nullptr)
        sqlite3_close_v2(database);
}

juce::File Store::defaultDatabaseFile()
{
    const auto overridePath = juce::SystemStats::getEnvironmentVariable("TINYASR_HISTORY_FILE", {});
    if (overridePath.isNotEmpty())
        return juce::File::getCurrentWorkingDirectory().getChildFile(overridePath);

#if JUCE_WINDOWS
    const auto localAppData = juce::SystemStats::getEnvironmentVariable("LOCALAPPDATA", {});
    const auto base = localAppData.isNotEmpty()
                          ? juce::File(localAppData)
                          : juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    return base.getChildFile("TinyASR/history.sqlite3");
#else
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory)
        .getChildFile(".local/share/TinyASR/history.sqlite3");
#endif
}

bool Store::isAvailable() const noexcept
{
    return database != nullptr;
}

juce::String Store::getError() const
{
    return database == nullptr && initializationError.isNotEmpty() ? initializationError : error;
}

std::optional<std::int64_t> Store::add(const Record& record)
{
    error.clear();
    if (database == nullptr)
        return std::nullopt;

    try
    {
        Transaction transaction(database);
        Statement statement(database,
                            "INSERT INTO transcriptions "
                            "(created_at_ms,source,name,path,language,language_probability,duration_seconds,"
                            "parameters_json,text,result_json) VALUES(?,?,?,?,?,?,?,?,?,?)");
        statement.bind(1, static_cast<std::int64_t>(record.created.toMilliseconds()));
        statement.bind(2, sourceName(record.source));
        statement.bind(3, record.sourceName);
        statement.bind(4, record.sourceFile.getFullPathName());
        statement.bind(5, juce::String::fromUTF8(record.result.language.c_str()));
        if (record.result.languageProbability.has_value())
            statement.bind(6, *record.result.languageProbability);
        else
            statement.bindNull(6);
        if (record.durationSeconds.has_value())
            statement.bind(7, *record.durationSeconds);
        else
            statement.bindNull(7);
        statement.bind(8, record.parametersJson);
        statement.bind(9, juce::String::fromUTF8(record.result.text.c_str()));
        statement.bind(10, juce::String::fromUTF8(record.result.toJson().c_str()));
        statement.step();
        const auto id = static_cast<std::int64_t>(sqlite3_last_insert_rowid(database));
        transaction.commit();
        return id;
    }
    catch (const std::exception& exception)
    {
        error = juce::String::fromUTF8(exception.what());
        return std::nullopt;
    }
}

std::vector<Record> Store::query(const Query& query)
{
    error.clear();
    std::vector<Record> records;
    if (database == nullptr)
        return records;

    try
    {
        std::string sql = "SELECT id,created_at_ms,source,name,path,language,language_probability,"
                          "duration_seconds,parameters_json,text,result_json FROM transcriptions WHERE 1=1";
        if (query.search.isNotEmpty())
            sql += " AND (text LIKE ? ESCAPE '\\' OR name LIKE ? ESCAPE '\\')";
        if (query.source.has_value())
            sql += " AND source=?";
        if (query.language.isNotEmpty())
            sql += " AND language=?";
        if (query.fromMilliseconds.has_value())
            sql += " AND created_at_ms>=?";
        if (query.toMilliseconds.has_value())
            sql += " AND created_at_ms<?";
        sql += " ORDER BY created_at_ms DESC,id DESC LIMIT ?";

        Statement statement(database, sql);
        int index = 1;
        if (query.search.isNotEmpty())
        {
            const auto pattern = "%" + escapeLike(query.search) + "%";
            statement.bind(index++, pattern);
            statement.bind(index++, pattern);
        }
        if (query.source.has_value())
            statement.bind(index++, sourceName(*query.source));
        if (query.language.isNotEmpty())
            statement.bind(index++, query.language);
        if (query.fromMilliseconds.has_value())
            statement.bind(index++, *query.fromMilliseconds);
        if (query.toMilliseconds.has_value())
            statement.bind(index++, *query.toMilliseconds);
        statement.bind(index++, static_cast<std::int64_t>(std::clamp(query.limit, 1, 1000)));

        while (statement.step())
        {
            auto* raw = statement.get();
            Record record;
            record.id = sqlite3_column_int64(raw, 0);
            record.created = juce::Time(sqlite3_column_int64(raw, 1));
            record.source = parseSource(columnText(raw, 2));
            record.sourceName = columnText(raw, 3);
            record.sourceFile = juce::File(columnText(raw, 4));
            record.durationSeconds = columnDouble(raw, 7);
            record.parametersJson = columnText(raw, 8);
            record.result = asr::parseTranscriptionResultJson(columnText(raw, 10).toRawUTF8());
            record.result.language = columnText(raw, 5).toStdString();
            record.result.languageProbability = columnDouble(raw, 6);
            record.result.text = columnText(raw, 9).toStdString();
            records.push_back(std::move(record));
        }
    }
    catch (const std::exception& exception)
    {
        error = juce::String::fromUTF8(exception.what());
        return {};
    }

    return records;
}

std::vector<std::string> Store::getLanguages()
{
    error.clear();
    std::vector<std::string> languages;
    if (database == nullptr)
        return languages;

    try
    {
        Statement statement(database, "SELECT DISTINCT language FROM transcriptions ORDER BY language");
        while (statement.step())
            languages.push_back(columnText(statement.get(), 0).toStdString());
    }
    catch (const std::exception& exception)
    {
        error = juce::String::fromUTF8(exception.what());
        return {};
    }
    return languages;
}

bool Store::remove(std::int64_t id)
{
    error.clear();
    if (database == nullptr)
        return false;

    try
    {
        Statement statement(database, "DELETE FROM transcriptions WHERE id=?");
        statement.bind(1, id);
        statement.step();
        return sqlite3_changes(database) > 0;
    }
    catch (const std::exception& exception)
    {
        error = juce::String::fromUTF8(exception.what());
        return false;
    }
}

bool Store::clear()
{
    error.clear();
    if (database == nullptr)
        return false;

    try
    {
        Transaction transaction(database);
        execute(database, "DELETE FROM transcriptions");
        transaction.commit();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = juce::String::fromUTF8(exception.what());
        return false;
    }
}
} // namespace desktop::history
