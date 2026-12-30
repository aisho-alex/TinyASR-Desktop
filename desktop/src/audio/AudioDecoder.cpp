#include "audio/AudioDecoder.h"

#include "audio/Process.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>

#if ! JUCE_WINDOWS
    #include <unistd.h>
#endif

namespace desktop::audio
{
namespace
{
using Clock = std::chrono::steady_clock;
constexpr auto pollInterval = std::chrono::milliseconds(100);
constexpr auto decodeInactivityTimeout = std::chrono::seconds(30);
constexpr auto probeTimeout = std::chrono::seconds(10);
constexpr std::size_t readBufferSize = 65'536;
constexpr std::size_t maximumErrorSize = 65'536;

bool isExecutable(const juce::File& file)
{
    if (! file.existsAsFile())
        return false;
#if JUCE_WINDOWS
    return true;
#else
    const auto path = file.getFullPathName().toUTF8();
    return ::access(path.getAddress(), X_OK) == 0;
#endif
}

juce::File findOnPath(const std::string& executable)
{
    const auto path = juce::SystemStats::getEnvironmentVariable("PATH", {}).toStdString();
#if JUCE_WINDOWS
    constexpr char separator = ';';
#else
    constexpr char separator = ':';
#endif
    std::size_t begin = 0;

    while (begin <= path.size())
    {
        const auto end = path.find(separator, begin);
        auto directory = path.substr(begin, end == std::string::npos ? std::string::npos : end - begin);
        if (directory.size() >= 2 && directory.front() == '"' && directory.back() == '"')
            directory = directory.substr(1, directory.size() - 2);
        const auto base = directory.empty() ? juce::File::getCurrentWorkingDirectory() : juce::File(directory);
        const auto candidate = base.getChildFile(executable);
        if (isExecutable(candidate))
            return candidate;

        if (end == std::string::npos)
            break;
        begin = end + 1;
    }

    return {};
}

juce::File findTool(const juce::File& executable, const std::string& name, const juce::String& environmentName)
{
    const auto overridePath = juce::SystemStats::getEnvironmentVariable(environmentName, {});
    if (overridePath.isNotEmpty())
        return juce::File::getCurrentWorkingDirectory().getChildFile(overridePath);

#if JUCE_WINDOWS
    const auto executableName = juce::String(name) + ".exe";
#else
    const juce::String executableName(name);
#endif
    const auto bundled = executable.getSiblingFile(executableName);
    if (isExecutable(bundled))
        return bundled;

    return findOnPath(executableName.toStdString());
}

void checkCancelled(const CancellationCallback& shouldCancel)
{
    if (shouldCancel && shouldCancel())
        throw asr::OperationCancelled();
}

std::string trimmed(const std::string& text)
{
    return juce::String::fromUTF8(text.c_str()).trim().toStdString();
}

void appendLimited(std::string& destination, const char* data, std::size_t size, std::size_t limit)
{
    destination.append(data, size);
    if (destination.size() > limit)
        destination.erase(0, destination.size() - limit);
}

template <typename Callback>
bool readAvailable(Process& process, ProcessStream stream, char* buffer, std::size_t capacity, Callback&& onData)
{
    const auto result = process.read(stream, buffer, capacity);
    if (result.status == ProcessReadStatus::closed)
        return false;
    if (result.status == ProcessReadStatus::data)
        onData(buffer, result.size);
    return true;
}

struct CapturedOutput
{
    int exitCode = -1;
    std::string output;
    std::string error;
};

CapturedOutput runCaptured(const std::vector<std::string>& arguments, std::chrono::milliseconds timeout,
                           const CancellationCallback& shouldCancel)
{
    auto process = Process::create(arguments);
    CapturedOutput result;
    bool outputOpen = true;
    bool errorOpen = true;
    std::optional<int> exitCode;
    std::array<char, readBufferSize> buffer {};
    const auto started = Clock::now();

    while (outputOpen || errorOpen || ! exitCode.has_value())
    {
        checkCancelled(shouldCancel);
        if (Clock::now() - started > timeout)
        {
            process->terminate();
            throw asr::AsrError("Превышено время ожидания FFprobe");
        }

        exitCode = process->tryWait();
        if (exitCode.has_value() && ! outputOpen && ! errorOpen)
            break;

        process->waitForOutput(pollInterval);
        if (outputOpen)
        {
            outputOpen = readAvailable(*process, ProcessStream::standardOutput, buffer.data(), buffer.size(),
                                       [&](const char* data, std::size_t size) {
                                           appendLimited(result.output, data, size, maximumErrorSize * 4);
                                       });
        }
        if (errorOpen)
        {
            errorOpen = readAvailable(*process, ProcessStream::standardError, buffer.data(), buffer.size(),
                                      [&](const char* data, std::size_t size) {
                                          appendLimited(result.error, data, size, maximumErrorSize);
                                      });
        }
    }

    result.exitCode = exitCode.value_or(-1);
    return result;
}

std::vector<std::string> ffmpegArguments(const juce::File& ffmpeg, const juce::File& input,
                                         std::optional<double> maxSeconds)
{
    std::vector<std::string> arguments {
        ffmpeg.getFullPathName().toStdString(), "-nostdin", "-v", "error"
    };
    if (maxSeconds.has_value())
        arguments.insert(arguments.end(), { "-t", std::to_string(*maxSeconds) });

    arguments.insert(arguments.end(), {
        "-i", input.getFullPathName().toStdString(),
        "-map", "0:a:0",
        "-ac", "1",
        "-ar", std::to_string(asr::sampleRate),
        "-f", "f32le",
        "pipe:1"
    });
    return arguments;
}
} // namespace

MediaTools MediaTools::resolve()
{
    return resolveForExecutable(juce::File::getSpecialLocation(juce::File::currentExecutableFile));
}

MediaTools MediaTools::resolveForExecutable(const juce::File& executable)
{
    return {
        findTool(executable, "ffmpeg", "TINYASR_FFMPEG"),
        findTool(executable, "ffprobe", "TINYASR_FFPROBE")
    };
}

AudioDecoder::AudioDecoder()
    : AudioDecoder(MediaTools::resolve())
{
}

AudioDecoder::AudioDecoder(MediaTools mediaTools)
    : tools(std::move(mediaTools))
{
    if (! isExecutable(tools.ffmpeg))
        throw asr::AsrError("FFmpeg не найден или не является исполняемым файлом. "
                            "Установите ffmpeg либо задайте TINYASR_FFMPEG.");
}

const MediaTools& AudioDecoder::getTools() const noexcept
{
    return tools;
}

std::optional<double> AudioDecoder::probeDuration(const juce::File& input,
                                                  CancellationCallback shouldCancel) const
{
    if (! isExecutable(tools.ffprobe))
        return std::nullopt;

    const std::vector<std::string> arguments {
        tools.ffprobe.getFullPathName().toStdString(),
        "-v", "error",
        "-select_streams", "a:0",
        "-show_entries", "format=duration",
        "-of", "default=noprint_wrappers=1:nokey=1",
        input.getFullPathName().toStdString()
    };

    try
    {
        const auto output = runCaptured(arguments, probeTimeout, shouldCancel);
        if (output.exitCode != 0)
            return std::nullopt;

        const auto duration = juce::String::fromUTF8(output.output.c_str()).trim().getDoubleValue();
        if (! std::isfinite(duration) || duration <= 0.0)
            return std::nullopt;
        return duration;
    }
    catch (const asr::OperationCancelled&)
    {
        throw;
    }
    catch (const asr::AsrError&)
    {
        return std::nullopt;
    }
}

void AudioDecoder::decode(const juce::File& input, std::optional<double> maxSeconds,
                          PcmCallback onPcm, CancellationCallback shouldCancel) const
{
    if (! input.existsAsFile())
        throw asr::AsrError("Входной файл не найден: " + input.getFullPathName().toStdString());
    if (! onPcm)
        throw asr::AsrError("Не задан обработчик PCM");
    if (maxSeconds.has_value() && (! std::isfinite(*maxSeconds) || *maxSeconds <= 0.0))
        throw asr::AsrError("Ограничение длительности декодирования должно быть положительным");

    checkCancelled(shouldCancel);
    auto process = Process::create(ffmpegArguments(tools.ffmpeg, input, maxSeconds));
    bool outputOpen = true;
    bool errorOpen = true;
    bool hasSignal = false;
    std::optional<int> exitCode;
    std::size_t totalSamples = 0;
    std::size_t carrySize = 0;
    std::array<char, 4> carry {};
    std::array<char, readBufferSize> buffer {};
    std::vector<char> assembled;
    std::vector<float> pcm;
    std::string error;
    auto lastActivity = Clock::now();

    const auto processBytes = [&](const char* data, std::size_t size)
    {
        assembled.resize(carrySize + size);
        if (carrySize > 0)
            std::memcpy(assembled.data(), carry.data(), carrySize);
        std::memcpy(assembled.data() + carrySize, data, size);

        const auto completeSize = assembled.size() - assembled.size() % sizeof(float);
        const auto sampleCount = completeSize / sizeof(float);
        if (sampleCount > 0)
        {
            pcm.resize(sampleCount);
            std::memcpy(pcm.data(), assembled.data(), completeSize);
            if (! hasSignal)
                hasSignal = std::any_of(pcm.begin(), pcm.end(), [](float sample) { return sample != 0.0F; });

            onPcm(pcm);
            totalSamples += sampleCount;
            lastActivity = Clock::now();
        }

        carrySize = assembled.size() - completeSize;
        if (carrySize > 0)
            std::memcpy(carry.data(), assembled.data() + completeSize, carrySize);
    };

    while (outputOpen || errorOpen || ! exitCode.has_value())
    {
        checkCancelled(shouldCancel);
        if (Clock::now() - lastActivity > decodeInactivityTimeout)
        {
            process->terminate();
            throw asr::AsrError("FFmpeg не передаёт данные более 30 секунд; декодирование остановлено");
        }

        exitCode = process->tryWait();
        if (exitCode.has_value() && ! outputOpen && ! errorOpen)
            break;

        process->waitForOutput(pollInterval);
        if (outputOpen)
        {
            outputOpen = readAvailable(*process, ProcessStream::standardOutput, buffer.data(), buffer.size(),
                                       [&](const char* data, std::size_t size) {
                                           lastActivity = Clock::now();
                                           processBytes(data, size);
                                       });
        }
        if (errorOpen)
        {
            errorOpen = readAvailable(*process, ProcessStream::standardError, buffer.data(), buffer.size(),
                                      [&](const char* data, std::size_t size) {
                                          appendLimited(error, data, size, maximumErrorSize);
                                      });
        }
    }

    if (exitCode.value_or(-1) != 0)
    {
        const auto details = trimmed(error);
        if (details.find("matches no streams") != std::string::npos)
            throw asr::AsrError("Входной файл не содержит аудиодорожки");
        throw asr::AsrError("Ошибка FFmpeg: "
                            + (details.empty() ? "код " + std::to_string(exitCode.value_or(-1)) : details));
    }
    if (carrySize != 0)
        throw asr::AsrError("FFmpeg вернул неполный float32 PCM-блок");
    if (totalSamples == 0)
        throw asr::AsrError("Аудиодорожка пуста");
    if (! hasSignal)
        throw asr::AsrError("Аудиодорожка содержит только тишину");
}
} // namespace desktop::audio
