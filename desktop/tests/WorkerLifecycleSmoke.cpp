#include "asr/TranscriptionWorker.h"
#include "TestUtilities.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <iostream>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
using namespace desktop::asr;
using namespace std::chrono_literals;

void require(bool condition, const std::string& message)
{
    if (! condition)
        throw std::runtime_error(message);
}

struct RunState
{
    std::mutex mutex;
    std::condition_variable condition;
    std::optional<TranscriptionOutcome> outcome;
    std::vector<double> fractions;
};

TranscriptionOutcome run(TranscriptionWorker& worker, const juce::File& input,
                         std::optional<std::chrono::milliseconds> cancelAfter,
                         RunState& state)
{
    TranscriptionWorker::Callbacks callbacks;
    callbacks.onProgress = [&](const TranscriptionProgress& progress)
    {
        if (progress.stage == TranscriptionStage::transcribing && progress.fraction.has_value())
        {
            const std::lock_guard lock(state.mutex);
            state.fractions.push_back(*progress.fraction);
        }
    };
    callbacks.onFinished = [&](TranscriptionOutcome value)
    {
        {
            const std::lock_guard lock(state.mutex);
            state.outcome = std::move(value);
        }
        state.condition.notify_all();
    };

    FileTranscriptionRequest request;
    request.input = input;
    request.language = "ru";
    request.options.beam = 1;
    require(worker.start(request, std::move(callbacks)), "Не удалось запустить worker");

    if (cancelAfter.has_value())
    {
        std::unique_lock lock(state.mutex);
        if (! state.condition.wait_for(lock, *cancelAfter, [&] { return state.outcome.has_value(); }))
            worker.cancel();
    }

    std::unique_lock lock(state.mutex);
    require(state.condition.wait_for(lock, 60s, [&] { return state.outcome.has_value(); }),
            "Worker не завершился за 60 секунд");
    auto result = std::move(*state.outcome);
    lock.unlock();

    const auto waitStarted = std::chrono::steady_clock::now();
    while (worker.isTranscribing() && std::chrono::steady_clock::now() - waitStarted < 2s)
        juce::Thread::sleep(1);
    require(! worker.isTranscribing(), "JUCE thread остался активным после onFinished");
    return result;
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
        require(argc >= 3, "Использование: TinyASRWorkerLifecycleSmoke SHORT_RU_WAV LONG_RU_AUDIO [MODELS_DIR]");
        const auto shortInput = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);
        const auto longInput = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
        const auto resources = argc > 3
                                   ? ResourceResolver::fromDirectory(juce::File::getCurrentWorkingDirectory().getChildFile(argv[3]))
                                   : ResourceResolver::resolve();
        AsrModelSettings settings;
        settings.threads = 2;
        AsrModel model(resources, settings);
        TranscriptionWorker worker(model);

        TranscriptionWorker::Callbacks duplicateCallbacks;
        require(worker.start({ shortInput, "ru", {} }, std::move(duplicateCallbacks)),
                "Не удалось запустить задачу для duplicate-start test");
        require(! worker.start({ shortInput, "ru", {} }, {}), "Повторный start активного worker не отклонён");
        worker.cancel();
        // The first run above deliberately uses no completion callback; wait for the real thread to finish.
        const auto cancellationStarted = std::chrono::steady_clock::now();
        while (worker.isTranscribing() && std::chrono::steady_clock::now() - cancellationStarted < 10s)
            juce::Thread::sleep(2);
        require(! worker.isTranscribing(), "Worker не остановился после немедленной отмены");

        RunState cancelledShort;
        auto outcome = run(worker, shortInput, 0ms, cancelledShort);
        require(outcome.completion == TranscriptionCompletion::cancelled && ! outcome.result.has_value(),
                "Немедленная отмена короткого файла не завершилась cancelled");

        RunState cancelledLong;
        outcome = run(worker, longInput, 200ms, cancelledLong);
        require(outcome.completion == TranscriptionCompletion::cancelled && ! outcome.result.has_value(),
                "Отмена длительного файла не завершилась cancelled");

        for (int iteration = 0; iteration < 2; ++iteration)
        {
            RunState successful;
            outcome = run(worker, shortInput, std::nullopt, successful);
            require(outcome.completion == TranscriptionCompletion::completed,
                    "Повторный запуск после отмены не завершился успешно: " + outcome.error);
            require(outcome.result.has_value() && ! outcome.result->words.empty()
                        && outcome.result->language == "ru",
                    "Повторный запуск вернул пустой результат");
            require(! successful.fractions.empty() && std::abs(successful.fractions.back() - 1.0) < 1.0e-12,
                    "Финальный прогресс не равен 100%");
            require(std::is_sorted(successful.fractions.begin(), successful.fractions.end()),
                    "Файловый прогресс не монотонен");
        }

        const auto destructionStarted = std::chrono::steady_clock::now();
        {
            TranscriptionWorker fastClose(model);
            require(fastClose.start({ longInput, "ru", {} }, {}), "Не удалось запустить fast-close задачу");
            juce::Thread::sleep(20);
            fastClose.cancel();
        }
        require(std::chrono::steady_clock::now() - destructionStarted < 10s,
                "Быстрое уничтожение активного worker заблокировалось");

        std::cout << "PASS: duplicate start, short/long cancellation, restart, progress and fast worker destruction\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
