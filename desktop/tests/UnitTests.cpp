#include "asr/AsrJson.h"
#include "asr/ResourceResolver.h"
#include "asr/ResultFormatting.h"
#include "asr/StreamingResultAccumulator.h"
#include "TestUtilities.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace
{
using namespace desktop::asr;
using desktop::tests::EnvironmentGuard;

void require(bool condition, const std::string& message)
{
    if (! condition)
        throw std::runtime_error(message);
}

template <typename Exception = AsrError, typename Callback>
void requireThrows(Callback&& callback, const std::string& message)
{
    try
    {
        callback();
    }
    catch (const Exception&)
    {
        return;
    }
    throw std::runtime_error(message);
}

Word word(std::string text, double start = 0.0, double end = 1.0,
          bool join = false, bool hasJoin = false)
{
    return { std::move(text), start, end, join, hasJoin };
}

struct TemporaryDirectory
{
    TemporaryDirectory()
    {
        directory = juce::File::getSpecialLocation(juce::File::tempDirectory)
                        .getNonexistentChildFile("TinyASRDesktop-unit-", ".tmp", false);
        require(directory.createDirectory().wasOk(), "Не удалось создать временный каталог");
    }

    ~TemporaryDirectory()
    {
        directory.deleteRecursively();
    }

    juce::File directory;
};

void testTextJoining()
{
    require(wordsToText({}).empty(), "Пустой список слов должен давать пустой текст");
    require(wordsToText({ word("  Привет  "), word("мир"), word("!", 0, 0, true, true) })
                == "Привет мир!",
            "join=true должен убирать пробел перед пунктуацией");
    require(wordsToText({ word("строка"), word("\n"), word("продолжение") })
                == "строка\nпродолжение",
            "Одиночный перенос соединён неверно");
    require(wordsToText({ word("абзац"), word("\n\n"), word("новый") }) == "абзац\n\nновый",
            "Двойной перенос соединён неверно");
    require(wordsToText({ word(" "), word("\n"), word("текст"), word("\n\n") }) == "текст",
            "Пустые и краевые переносы должны отбрасываться");

    TranscriptionResult result;
    result.words = { word("one"), word("\n\n"), word("two"), word(".", 0, 0, true, true) };
    result.rebuildText();
    require(result.text == "one\n\ntwo.", "TranscriptionResult::rebuildText изменил правила соединения");
}

void testJsonRoundTrip()
{
    TranscriptionResult original;
    original.language = "ru";
    original.languageProbability = 0.9375;
    original.words = {
        word("Привет", 0.125, 0.75),
        word("мир", 0.75, 1.5, false, true),
        word("\n\n", 1.5, 1.5, true, true),
        word("тест \"JSON\" \\ ✓", 1.5, 2.25)
    };
    original.rebuildText();

    const auto formatted = original.toJson(true);
    require(formatted.find('\n') != std::string::npos, "Formatted JSON должен содержать переносы");
    const auto compact = original.toJson(false);
    require(compact.find('\n') == std::string::npos, "Compact JSON не должен содержать formatting-переносов");

    const auto restored = parseTranscriptionResultJson(formatted.c_str());
    require(restored.language == original.language, "Язык не пережил JSON round-trip");
    require(restored.languageProbability.has_value()
                && std::abs(*restored.languageProbability - 0.9375) < 1.0e-12,
            "Вероятность не пережила JSON round-trip");
    require(restored.text == original.text, "UTF-8 текст не пережил JSON round-trip");
    require(restored.words.size() == original.words.size(), "Потеряны слова при JSON round-trip");
    require(std::abs(restored.words[0].start - 0.125) < 1.0e-12
                && std::abs(restored.words[0].end - 0.75) < 1.0e-12,
            "Double-таймкоды не сохранились");
    require(! restored.words[0].hasJoin, "Отсутствующий join не должен появляться");
    require(restored.words[1].hasJoin && ! restored.words[1].join, "join=false не сохранился");
    require(restored.words[2].hasJoin && restored.words[2].join, "join=true не сохранился");
    require(restored.words[3].text == original.words[3].text, "Экранирование JSON повреждено");

    TranscriptionResult withoutProbability;
    withoutProbability.language = "en";
    withoutProbability.text = "text";
    const auto parsed = parseTranscriptionResultJson(withoutProbability.toJson().c_str());
    require(! parsed.languageProbability.has_value(), "null language_probability должен оставаться nullopt");
}

void testJsonErrorsAndEvents()
{
    require(parseWordsJson(nullptr).empty(), "nullptr от C API должен давать пустой список");
    require(parseStreamingEventsJson(nullptr).empty(), "nullptr событий должен давать пустой список");
    requireThrows([] { parseWordsJson("not json"); }, "Некорректный JSON не отклонён");
    requireThrows([] { parseWordsJson("{}"); }, "Объект вместо массива слов не отклонён");
    requireThrows([] { parseWordsJson("[{}]"); }, "Слово без text не отклонено");
    requireThrows([] { parseWordsJson("[{\"text\":\"x\",\"start\":0}]"); },
                  "Слово без end не отклонено");
    requireThrows([] { parseWordsJson("[{\"text\":\"x\",\"start\":\"0\",\"end\":1}]"); },
                  "Строковый таймкод не отклонён");
    requireThrows([] { parseWordsJson("[{\"text\":\"x\",\"start\":0,\"end\":1,\"join\":1}]"); },
                  "Небулево join не отклонено");
    requireThrows([] { parseTranscriptionResultJson("[]"); }, "Массив вместо результата не отклонён");
    requireThrows([] { parseTranscriptionResultJson("{\"language\":\"ru\"}"); },
                  "Результат без text не отклонён");

    const auto events = parseStreamingEventsJson(
        "[{\"type\":\"partial\",\"open\":[{\"text\":\"a\",\"start\":0,\"end\":1}],"
        "\"tail\":[{\"text\":\"b\",\"start\":1,\"end\":2}]},"
        "{\"type\":\"commit\",\"words\":[{\"text\":\"c\",\"start\":2,\"end\":3}]},"
        "{\"type\":\"eou\",\"at\":3.5,\"p\":0.8},{\"type\":\"future\"}]");
    require(events.size() == 4, "Не все streaming-события разобраны");
    require(events[0].type == StreamingEvent::Type::partial
                && events[0].open.size() == 1 && events[0].tail.size() == 1,
            "partial open/tail разобран неверно");
    require(events[1].type == StreamingEvent::Type::commit && events[1].words.size() == 1,
            "commit разобран неверно");
    require(events[2].type == StreamingEvent::Type::endOfTurn
                && events[2].at == 3.5 && events[2].probability == 0.8,
            "eou at/p разобраны неверно");
    require(events[3].type == StreamingEvent::Type::unknown, "Неизвестное событие должно игнорироваться безопасно");
}

void testFormatting()
{
    require(formatTimestamp(0.0) == "00:00.000", "Нулевой таймкод отформатирован неверно");
    require(formatTimestamp(1.2344) == "00:01.234", "Миллисекунды округлены неверно");
    require(formatTimestamp(59.9996) == "01:00.000", "Перенос минуты при округлении неверен");
    require(formatTimestamp(61.005) == "01:01.005", "MM:SS.mmm отформатирован неверно");
    require(formatTimestamp(3661.007) == "01:01:01.007", "HH:MM:SS.mmm отформатирован неверно");
    require(formatTimestamp(-5.0) == "00:00.000", "Отрицательный таймкод должен ограничиваться нулём");
    require(formatTimestamp(std::numeric_limits<double>::quiet_NaN()) == "00:00.000",
            "NaN-таймкод должен обрабатываться безопасно");
    require(formatTimestamp(std::numeric_limits<double>::infinity()) == "00:00.000",
            "Бесконечный таймкод должен обрабатываться безопасно");
    require(formatDuration(59.6) == "1:00", "Длительность должна округляться до секунды");
    require(formatDuration(3600.0) == "1:00:00", "Часовая длительность отформатирована неверно");
    require(formatDuration(-1.0) == "0:00", "Отрицательная длительность должна ограничиваться нулём");
    require(formatWordText(word("\n")) == "\\n", "Перенос в таблице должен быть escaped");
    require(formatWordText(word("\n\n")) == "\\n\\n", "Двойной перенос в таблице должен быть escaped");
    require(formatWordText(word("слово")) == "слово", "Обычное слово в таблице изменено");
}

void testStreamingAccumulator()
{
    StreamingResultAccumulator accumulator;
    StreamingEvent partial;
    partial.type = StreamingEvent::Type::partial;
    partial.open = { word("open") };
    partial.tail = { word("tail") };
    accumulator.apply(partial);
    require(wordsToText(accumulator.getPartialWords()) == "open tail",
            "partial open/tail соединены неверно");
    require(accumulator.getCommittedWords().empty(), "partial не должен попадать в committed");

    StreamingEvent commit;
    commit.type = StreamingEvent::Type::commit;
    commit.words = { word("первый"), word("\n\n"), word("второй") };
    accumulator.apply(commit);
    require(wordsToText(accumulator.getCommittedWords()) == "первый\n\nвторой",
            "commit добавлен неверно");
    require(accumulator.getPartialWords().empty(), "commit должен очищать partial");

    accumulator.apply(partial);
    StreamingEvent eou;
    eou.type = StreamingEvent::Type::endOfTurn;
    accumulator.apply(eou);
    require(wordsToText(accumulator.getPartialWords()) == "open tail", "eou не должен стирать partial");

    StreamingEvent replace;
    replace.type = StreamingEvent::Type::replace;
    replace.words = { word("заменённый"), word("текст", 0, 0, true, true) };
    accumulator.apply(replace);
    require(wordsToText(accumulator.getCommittedWords()) == "заменённыйтекст",
            "replace должен заменять весь committed без дублирования");
    require(accumulator.getPartialWords().empty(), "replace должен очищать partial");

    accumulator.apply(partial);
    auto result = accumulator.finish("ru", 0.75);
    require(result.language == "ru" && result.languageProbability == 0.75,
            "Метаданные финального streaming-результата неверны");
    require(result.text == "заменённыйтекст", "Stop добавил partial в финальный текст");
    require(accumulator.getPartialWords().empty(), "Stop должен очищать partial");

    StreamingEvent unknown;
    unknown.type = StreamingEvent::Type::unknown;
    unknown.words = { word("ignored") };
    accumulator.apply(unknown);
    require(wordsToText(accumulator.getCommittedWords()) == "заменённыйтекст",
            "unknown-событие изменило результат");
}

void createResource(const juce::File& directory, const juce::String& name, const juce::String& value = "x")
{
    require(directory.createDirectory().wasOk(), "Не удалось создать test resource directory");
    require(directory.getChildFile(name).replaceWithText(value), "Не удалось создать test resource");
}

void testResourceResolver()
{
    TemporaryDirectory temporary;
    EnvironmentGuard overrideVariable("TINYASR_MODELS_DIR");
    const auto root = temporary.directory;
    const auto bundled = root.getChildFile("app/usr/share/tinyasr-desktop/models");
    const auto developer = root.getChildFile("models");
    const auto overrideDirectory = root.getChildFile("override");
    const auto executable = root.getChildFile("app/usr/bin/TinyASRDesktop");
    require(executable.getParentDirectory().createDirectory().wasOk(), "Не удалось создать AppDir test tree");
    createResource(bundled, "en-ru-uk.tzf");
    createResource(bundled, "silero_vad.onnx");
    createResource(developer, "en-ru-uk.tzf");
    createResource(developer, "silero_vad.onnx");
    for (const auto* name : { "en-ru-uk.tzf", "silero_vad.onnx", "tinypar.tpar", "tinylid.bin" })
        createResource(overrideDirectory, name);

    overrideVariable.clear();
    const auto bundledResult = ResourceResolver::resolveForExecutable(executable);
    require(bundledResult.model == bundled.getChildFile("en-ru-uk.tzf"),
            "AppImage resources должны иметь приоритет над developer models");
    bundledResult.validate(false, false);
    requireThrows([&] { bundledResult.validate(true, false); }, "Отсутствующий tinypar не обнаружен");
    requireThrows([&] { bundledResult.validate(false, true); }, "Отсутствующий tinylid не обнаружен");

    overrideVariable.set(overrideDirectory.getFullPathName());
    const auto overridden = ResourceResolver::resolveForExecutable(executable);
    require(overridden.model == overrideDirectory.getChildFile("en-ru-uk.tzf"),
            "TINYASR_MODELS_DIR не имеет приоритета");
    overridden.validate(true, true);

    overrideVariable.clear();
    require(bundled.deleteRecursively(), "Не удалось скрыть bundled test resources");
    const auto developerResult = ResourceResolver::resolveForExecutable(executable);
    require(developerResult.model == developer.getChildFile("en-ru-uk.tzf"),
            "Поиск developer models в родительских каталогах не работает");

    TemporaryDirectory missingTemporary;
    const auto missingExecutable = missingTemporary.directory.getChildFile("empty/usr/bin/TinyASRDesktop");
    require(missingExecutable.getParentDirectory().createDirectory().wasOk(), "Не удалось создать empty test tree");
    requireThrows([&] { ResourceResolver::resolveForExecutable(missingExecutable); },
                  "Отсутствие моделей должно давать понятную ошибку");

    createResource(developer, "en-ru-uk.tzf", "");
    try
    {
        developerResult.validate(false, false);
        throw std::runtime_error("Пустая модель не отклонена");
    }
    catch (const AsrError& error)
    {
        require(juce::String::fromUTF8(error.what()).contains(juce::String(u8"Файл модели")),
                "UTF-8 описание отсутствующей модели повреждено");
    }

#if JUCE_WINDOWS
    TemporaryDirectory windowsTemporary;
    const auto windowsModels = windowsTemporary.directory.getChildFile("bundle/models");
    const auto windowsExecutable = windowsTemporary.directory.getChildFile("bundle/TinyASRDesktop.exe");
    createResource(windowsModels, "en-ru-uk.tzf");
    createResource(windowsModels, "silero_vad.onnx");
    const auto windowsResult = ResourceResolver::resolveForExecutable(windowsExecutable);
    require(windowsResult.model == windowsModels.getChildFile("en-ru-uk.tzf"),
            "Windows sibling models должны находиться рядом с executable");
#endif
}

} // namespace

int main()
{
    const std::vector<std::pair<std::string, std::function<void()>>> tests {
        { "text joining and newlines", testTextJoining },
        { "JSON round-trip", testJsonRoundTrip },
        { "JSON validation and streaming events", testJsonErrorsAndEvents },
        { "timestamps and durations", testFormatting },
        { "streaming accumulator and Stop", testStreamingAccumulator },
        { "resource resolver", testResourceResolver }
    };

    int failures = 0;
    for (const auto& [name, test] : tests)
    {
        try
        {
            test();
            std::cout << "PASS: " << name << '\n';
        }
        catch (const std::exception& error)
        {
            ++failures;
            std::cerr << "FAIL: " << name << ": " << error.what() << '\n';
        }
    }

    if (failures != 0)
    {
        std::cerr << failures << " unit test group(s) failed\n";
        return 1;
    }
    std::cout << "All " << tests.size() << " unit test groups passed\n";
    return 0;
}
