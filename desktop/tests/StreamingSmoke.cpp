#include "asr/LanguageIdentifier.h"
#include "asr/StreamingResultAccumulator.h"
#include "asr/StreamingSession.h"
#include "audio/AudioDecoder.h"
#include "TestUtilities.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <optional>

namespace
{
using namespace desktop::asr;

struct Options
{
    juce::File input;
    std::optional<juce::File> modelsDirectory;
    std::string language = "auto";
    std::optional<std::string> expectedLanguage;
    std::optional<std::string> expectedText;
    StreamingOptions streaming;
    AsrModelSettings model;
    bool showEvents = false;
};

std::string requiredValue(int& index, int argc, char** argv)
{
    if (++index >= argc)
        throw AsrError("После параметра требуется значение");
    return argv[index];
}

Options parseOptions(int argc, char** argv)
{
    Options options;
    bool haveInput = false;
    for (int index = 1; index < argc; ++index)
    {
        const std::string argument = argv[index];
        if (argument == "--help" || argument == "-h")
        {
            std::cout << "Использование: " << argv[0]
                      << " INPUT [--language auto|en|ru|uk] [--beam N] [--threads N]"
                         " [--models-dir PATH] [--no-paragraphs] [--events]"
                         " [--expect-language CODE] [--expect-text TEXT]\n";
            std::exit(0);
        }
        if (argument == "--models-dir")
            options.modelsDirectory = juce::File::getCurrentWorkingDirectory().getChildFile(requiredValue(index, argc, argv));
        else if (argument == "--language")
            options.language = juce::String(requiredValue(index, argc, argv)).toLowerCase().toStdString();
        else if (argument == "--expect-language")
            options.expectedLanguage = requiredValue(index, argc, argv);
        else if (argument == "--expect-text")
            options.expectedText = requiredValue(index, argc, argv);
        else if (argument == "--beam")
            options.streaming.beam = static_cast<std::uint32_t>(std::stoul(requiredValue(index, argc, argv)));
        else if (argument == "--threads")
            options.model.threads = static_cast<std::uint32_t>(std::stoul(requiredValue(index, argc, argv)));
        else if (argument == "--no-paragraphs")
            options.model.paragraphs = false;
        else if (argument == "--events")
            options.showEvents = true;
        else if (! haveInput && ! argument.empty() && argument.front() != '-')
        {
            options.input = juce::File::getCurrentWorkingDirectory().getChildFile(argument);
            haveInput = true;
        }
        else
            throw AsrError("Неизвестный параметр: " + argument);
    }
    if (! haveInput)
        throw AsrError("Укажите входной аудио- или видеофайл");
    return options;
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
        desktop::audio::AudioDecoder decoder;

        auto language = options.language;
        std::optional<LanguageDetection> detection;
        if (language == "auto")
        {
            std::vector<float> sample;
            sample.reserve(languageDetectionSamples);
            decoder.decode(options.input, 30.0,
                           [&](std::span<const float> pcm) { sample.insert(sample.end(), pcm.begin(), pcm.end()); });
            LanguageIdentifier identifier(resources, 1);
            detection = identifier.detect(sample, model.getLanguages());
            language = detection->language;
        }

        StreamingSession session(model, language, options.streaming);
        StreamingResultAccumulator accumulator;
        std::size_t partialEvents = 0;
        std::size_t commitEvents = 0;
        std::size_t replaceEvents = 0;
        std::size_t endOfTurnEvents = 0;

        const auto apply = [&](const std::vector<StreamingEvent>& events)
        {
            for (const auto& event : events)
            {
                switch (event.type)
                {
                    case StreamingEvent::Type::partial: ++partialEvents; break;
                    case StreamingEvent::Type::commit: ++commitEvents; break;
                    case StreamingEvent::Type::replace: ++replaceEvents; break;
                    case StreamingEvent::Type::endOfTurn: ++endOfTurnEvents; break;
                    case StreamingEvent::Type::unknown: break;
                }
            }
            accumulator.apply(events);
        };

        decoder.decode(options.input, std::nullopt,
                       [&](std::span<const float> pcm)
                       {
                           for (std::size_t offset = 0; offset < pcm.size(); offset += 320)
                           {
                               const auto count = std::min<std::size_t>(320, pcm.size() - offset);
                               apply(session.push(pcm.subspan(offset, count)));
                           }
                       });
        apply(session.finish());

        auto result = accumulator.finish(session.getLanguage(),
                                         detection.has_value()
                                             ? std::optional<double>(detection->probability)
                                             : std::nullopt);
        if (options.showEvents)
        {
            std::cerr << "partial=" << partialEvents << " commit=" << commitEvents
                      << " replace=" << replaceEvents << " eou=" << endOfTurnEvents << '\n';
        }
        if (result.words.empty())
            throw AsrError("Streaming-сессия завершилась без слов");
        if (options.expectedLanguage.has_value() && result.language != *options.expectedLanguage)
            throw AsrError("Неожиданный streaming-язык: " + result.language
                           + " (ожидался " + *options.expectedLanguage + ")");
        if (options.expectedText.has_value() && result.text.find(*options.expectedText) == std::string::npos)
            throw AsrError("В streaming-результате нет ожидаемого текста: " + *options.expectedText);

        std::cout << result.toJson() << '\n';
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
}
