#include "asr/TranscriptionWorker.h"
#include "TestUtilities.h"

#include <juce_core/juce_core.h>

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <mutex>
#include <optional>

namespace
{
using namespace desktop::asr;

struct SmokeOptions
{
    juce::File input;
    std::optional<juce::File> modelsDirectory;
    std::optional<juce::File> ffmpeg;
    std::optional<juce::File> ffprobe;
    std::optional<double> cancelAfterSeconds;
    bool showProgress = false;
    std::string language = "auto";
    std::optional<std::string> expectedLanguage;
    std::optional<std::string> expectedText;
    TranscriptionOptions transcription;
    AsrModelSettings model;
};

void printUsage(const char* executable)
{
    std::cout << "Использование: " << executable << " INPUT [параметры]\n"
              << "  INPUT                   Аудио или видео, поддерживаемое FFmpeg\n"
              << "  --models-dir PATH       Каталог en-ru-uk.tzf и вспомогательных моделей\n"
              << "  --ffmpeg PATH           Явный путь к FFmpeg\n"
              << "  --ffprobe PATH          Явный путь к FFprobe\n"
              << "  --language auto|en|ru|uk (по умолчанию auto)\n"
              << "  --expect-language CODE  Проверить язык результата для integration test\n"
              << "  --expect-text TEXT      Проверить подстроку результата для integration test\n"
              << "  --beam N                Ширина beam search (по умолчанию 4)\n"
              << "  --threads N             Потоки CPU (по умолчанию до 4)\n"
              << "  --no-paragraphs         Отключить tinypar\n"
              << "  --title TEXT            Контекст: название\n"
              << "  --description TEXT      Контекст: описание\n"
              << "  --caption TEXT          Контекст: подпись\n"
              << "  --context-score N       Сила контекстной подсказки (по умолчанию 1.5)\n"
              << "  --progress              Печатать прогресс worker thread в stderr\n"
              << "  --cancel-after SECONDS  Запросить отмену через указанное время\n";
}

std::uint32_t parseUnsigned(const std::string& text, const std::string& option)
{
    std::size_t consumed = 0;
    const auto value = std::stoul(text, &consumed);
    if (consumed != text.size() || value == 0 || value > std::numeric_limits<std::uint32_t>::max())
        throw AsrError("Некорректное значение " + option + ": " + text);
    return static_cast<std::uint32_t>(value);
}

double parseNonNegative(const std::string& text, const std::string& option)
{
    std::size_t consumed = 0;
    const auto value = std::stod(text, &consumed);
    if (consumed != text.size() || ! std::isfinite(value) || value < 0.0)
        throw AsrError("Некорректное значение " + option + ": " + text);
    return value;
}

std::string requiredValue(int& index, int argc, char** argv)
{
    if (++index >= argc)
        throw AsrError("После " + std::string(argv[index - 1]) + " требуется значение");
    return argv[index];
}

juce::File pathFromCurrentDirectory(const std::string& path)
{
    return juce::File::getCurrentWorkingDirectory().getChildFile(path);
}

SmokeOptions parseOptions(int argc, char** argv)
{
    SmokeOptions options;
    bool haveInput = false;

    for (int index = 1; index < argc; ++index)
    {
        const std::string argument = argv[index];
        if (argument == "--help" || argument == "-h")
        {
            printUsage(argv[0]);
            std::exit(0);
        }
        if (argument == "--models-dir")
            options.modelsDirectory = pathFromCurrentDirectory(requiredValue(index, argc, argv));
        else if (argument == "--ffmpeg")
            options.ffmpeg = pathFromCurrentDirectory(requiredValue(index, argc, argv));
        else if (argument == "--ffprobe")
            options.ffprobe = pathFromCurrentDirectory(requiredValue(index, argc, argv));
        else if (argument == "--language")
            options.language = juce::String(requiredValue(index, argc, argv)).toLowerCase().toStdString();
        else if (argument == "--expect-language")
            options.expectedLanguage = requiredValue(index, argc, argv);
        else if (argument == "--expect-text")
            options.expectedText = requiredValue(index, argc, argv);
        else if (argument == "--beam")
            options.transcription.beam = parseUnsigned(requiredValue(index, argc, argv), "--beam");
        else if (argument == "--threads")
            options.model.threads = parseUnsigned(requiredValue(index, argc, argv), "--threads");
        else if (argument == "--no-paragraphs")
            options.model.paragraphs = false;
        else if (argument == "--title")
            options.transcription.title = requiredValue(index, argc, argv);
        else if (argument == "--description")
            options.transcription.description = requiredValue(index, argc, argv);
        else if (argument == "--caption")
            options.transcription.caption = requiredValue(index, argc, argv);
        else if (argument == "--context-score")
            options.transcription.contextScore = std::stof(requiredValue(index, argc, argv));
        else if (argument == "--cancel-after")
            options.cancelAfterSeconds = parseNonNegative(requiredValue(index, argc, argv), "--cancel-after");
        else if (argument == "--progress")
            options.showProgress = true;
        else if (! argument.empty() && argument.front() == '-')
            throw AsrError("Неизвестный параметр: " + argument);
        else if (! haveInput)
        {
            options.input = pathFromCurrentDirectory(argument);
            haveInput = true;
        }
        else
            throw AsrError("Указано больше одного входного файла");
    }

    if (! haveInput)
        throw AsrError("Укажите входной аудио- или видеофайл");
    return options;
}

const char* stageName(TranscriptionStage stage)
{
    switch (stage)
    {
        case TranscriptionStage::probing: return "probe";
        case TranscriptionStage::detectingLanguage: return "language";
        case TranscriptionStage::transcribing: return "transcribe";
    }
    return "unknown";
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
        const auto options = parseOptions(argc, argv);
        const auto resources = options.modelsDirectory.has_value()
                                   ? ResourceResolver::fromDirectory(*options.modelsDirectory)
                                   : ResourceResolver::resolve();
        AsrModel model(resources, options.model);

        auto tools = desktop::audio::MediaTools::resolve();
        if (options.ffmpeg.has_value())
            tools.ffmpeg = *options.ffmpeg;
        if (options.ffprobe.has_value())
            tools.ffprobe = *options.ffprobe;
        TranscriptionWorker worker(model, tools);

        std::mutex mutex;
        std::condition_variable condition;
        std::optional<TranscriptionOutcome> outcome;
        bool finished = false;

        TranscriptionWorker::Callbacks callbacks;
        callbacks.onFinished = [&](TranscriptionOutcome value)
        {
            {
                const std::lock_guard lock(mutex);
                outcome = std::move(value);
                finished = true;
            }
            condition.notify_one();
        };
        if (options.showProgress)
        {
            callbacks.onProgress = [](const TranscriptionProgress& progress)
            {
                std::cerr << stageName(progress.stage) << " ";
                if (progress.fraction.has_value())
                    std::cerr << std::fixed << std::setprecision(1) << *progress.fraction * 100.0 << "%";
                else
                    std::cerr << "--";
                std::cerr << " processed=" << std::fixed << std::setprecision(2) << progress.processedSeconds;
                if (progress.totalSeconds.has_value())
                    std::cerr << "/" << *progress.totalSeconds;
                std::cerr << '\n';
            };
        }

        if (! worker.start({ options.input, options.language, options.transcription }, std::move(callbacks)))
            throw AsrError("Не удалось запустить worker thread");

        std::unique_lock lock(mutex);
        if (options.cancelAfterSeconds.has_value())
        {
            const auto timeout = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::duration<double>(*options.cancelAfterSeconds));
            if (! condition.wait_for(lock, timeout, [&] { return finished; }))
                worker.cancel();
        }
        condition.wait(lock, [&] { return finished; });
        auto finalOutcome = std::move(*outcome);
        lock.unlock();
        // onFinished notifies before the worker callback returns. Do not destroy
        // the condition variable until that callback and the JUCE thread finish.
        while (worker.isTranscribing())
            juce::Thread::sleep(1);

        switch (finalOutcome.completion)
        {
            case TranscriptionCompletion::completed:
                if (! finalOutcome.result.has_value() || finalOutcome.result->words.empty())
                    throw AsrError("Файловая транскрибация завершилась без слов");
                if (options.expectedLanguage.has_value()
                    && finalOutcome.result->language != *options.expectedLanguage)
                    throw AsrError("Неожиданный язык результата: " + finalOutcome.result->language
                                   + " (ожидался " + *options.expectedLanguage + ")");
                if (options.expectedText.has_value()
                    && finalOutcome.result->text.find(*options.expectedText) == std::string::npos)
                    throw AsrError("В результате нет ожидаемого текста: " + *options.expectedText);
                std::cout << finalOutcome.result->toJson() << '\n';
                return 0;
            case TranscriptionCompletion::cancelled:
                std::cerr << "Отменено\n";
                return 130;
            case TranscriptionCompletion::failed:
                std::cerr << "Ошибка: " << finalOutcome.error << '\n';
                return 1;
        }
        return 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
}
