#include "audio/AudioDecoder.h"
#include "TestUtilities.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
using desktop::asr::AsrError;
using desktop::asr::OperationCancelled;
using desktop::audio::AudioDecoder;
using desktop::audio::MediaTools;

std::filesystem::path nativePath(const juce::File& file)
{
#if JUCE_WINDOWS
    return file.getFullPathName().toWideCharPointer();
#else
    return file.getFullPathName().toStdString();
#endif
}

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

void write16(std::ostream& stream, std::uint16_t value)
{
    const char bytes[] { static_cast<char>(value & 0xff), static_cast<char>(value >> 8) };
    stream.write(bytes, 2);
}

void write32(std::ostream& stream, std::uint32_t value)
{
    const char bytes[] {
        static_cast<char>(value & 0xff), static_cast<char>((value >> 8) & 0xff),
        static_cast<char>((value >> 16) & 0xff), static_cast<char>((value >> 24) & 0xff)
    };
    stream.write(bytes, 4);
}

void writeWave(const juce::File& file, double seconds, bool signal)
{
    constexpr std::uint32_t rate = desktop::asr::sampleRate;
    const auto count = static_cast<std::uint32_t>(seconds * rate);
    std::ofstream stream(nativePath(file), std::ios::binary | std::ios::trunc);
    require(stream.is_open(), "Не удалось создать WAV fixture");
    stream.write("RIFF", 4);
    write32(stream, 36 + count * 2);
    stream.write("WAVEfmt ", 8);
    write32(stream, 16);
    write16(stream, 1);
    write16(stream, 1);
    write32(stream, rate);
    write32(stream, rate * 2);
    write16(stream, 2);
    write16(stream, 16);
    stream.write("data", 4);
    write32(stream, count * 2);
    for (std::uint32_t index = 0; index < count; ++index)
    {
        const auto sample = signal
                                ? static_cast<std::int16_t>(8'000.0 * std::sin(2.0 * 3.14159265358979323846
                                                                               * 440.0 * index / rate))
                                : std::int16_t { 0 };
        write16(stream, static_cast<std::uint16_t>(sample));
    }
    stream.close();
    require(stream.good(), "Не удалось записать WAV fixture");
}

std::size_t decodeAndCount(const AudioDecoder& decoder, const juce::File& input,
                           std::optional<double> maximum = std::nullopt)
{
    std::size_t samples = 0;
    decoder.decode(input, maximum, [&](std::span<const float> pcm)
    {
        samples += pcm.size();
        require(std::all_of(pcm.begin(), pcm.end(), [](float value) { return std::isfinite(value); }),
                "FFmpeg вернул нечисловой PCM");
    });
    return samples;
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
        const auto directory = juce::File::getCurrentWorkingDirectory().getChildFile(
            argc > 1 ? argv[1] : "/tmp/opencode/tinyasr-media-smoke");
        require(directory.createDirectory().wasOk(), "Не удалось создать test directory");
        const auto valid = directory.getChildFile("valid.wav");
        const auto silence = directory.getChildFile("silence.wav");
        const auto corrupt = directory.getChildFile("corrupt.bin");
        writeWave(valid, 2.0, true);
        writeWave(silence, 0.25, false);
        require(corrupt.replaceWithData("not an audio file", 18), "Не удалось создать corrupt fixture");

        AudioDecoder decoder;
        const auto duration = decoder.probeDuration(valid);
        require(duration.has_value() && std::abs(*duration - 2.0) < 0.02, "FFprobe вернул неверную длительность");
        require(decodeAndCount(decoder, valid) == 32'000, "WAV декодирован с неверным числом samples");
        require(decodeAndCount(decoder, valid, 0.25) == 4'000, "Ограничение decode duration не работает");
        requireThrows<OperationCancelled>(
            [&] { decoder.decode(valid, std::nullopt, [](std::span<const float>) {}, [] { return true; }); },
            "Отмена до запуска FFmpeg не обработана");
        requireThrows([&] { decodeAndCount(decoder, valid, 0.0); }, "Нулевой decode limit не отклонён");
        requireThrows([&] { decodeAndCount(decoder, silence); }, "Цифровая тишина не отклонена");
        requireThrows([&] { decodeAndCount(decoder, corrupt); }, "Повреждённый файл не отклонён");
        requireThrows([&] { decodeAndCount(decoder, directory.getChildFile("missing.wav")); },
                      "Отсутствующий входной файл не отклонён");

        bool cancelAfterPcm = false;
        const auto started = std::chrono::steady_clock::now();
        requireThrows<OperationCancelled>(
            [&]
            {
                decoder.decode(valid, std::nullopt,
                               [&](std::span<const float>) { cancelAfterPcm = true; },
                               [&] { return cancelAfterPcm; });
            },
            "Отмена после PCM-порции не обработана");
        require(std::chrono::steady_clock::now() - started < std::chrono::seconds(5),
                "Отмена FFmpeg заняла слишком много времени");

        auto noProbeTools = decoder.getTools();
        noProbeTools.ffprobe = directory.getChildFile("missing-ffprobe");
        AudioDecoder noProbe(noProbeTools);
        require(! noProbe.probeDuration(valid).has_value(), "Отсутствующий FFprobe должен быть optional");
        require(decodeAndCount(noProbe, valid, 0.1) == 1'600, "Без FFprobe декодирование должно работать");

        auto badTools = decoder.getTools();
        badTools.ffmpeg = directory.getChildFile("missing-ffmpeg");
        requireThrows([&] { AudioDecoder invalid(badTools); }, "Отсутствующий FFmpeg не отклонён");

#if JUCE_WINDOWS
        const auto fake = juce::File(TINYASR_FAKE_PROCESS_PATH);
        badTools.ffmpeg = fake;
#else
        const auto fake = directory.getChildFile("fake-ffmpeg.sh");
        const juce::String fakeScript("#!/bin/sh\necho synthetic-ffmpeg-error >&2\nexit 7\n");
        require(fake.replaceWithData(fakeScript.toRawUTF8(), static_cast<std::size_t>(fakeScript.getNumBytesAsUTF8())),
                "Не удалось создать fake FFmpeg");
        fake.setExecutePermission(true);
        badTools.ffmpeg = fake;
#endif
        AudioDecoder failed(badTools);
        try
        {
            decodeAndCount(failed, valid);
            throw std::runtime_error("Fake FFmpeg failure не отклонён");
        }
        catch (const AsrError& error)
        {
            require(juce::String::fromUTF8(error.what()).contains("synthetic-ffmpeg-error"),
                    "stderr FFmpeg потерян в сообщении об ошибке");
        }

        if (argc > 2)
            requireThrows([&] { decodeAndCount(decoder, juce::File::getCurrentWorkingDirectory().getChildFile(argv[2])); },
                          "Видео без аудиодорожки не отклонено");

        valid.deleteFile();
        silence.deleteFile();
        corrupt.deleteFile();
#if ! JUCE_WINDOWS
        fake.deleteFile();
#endif
        std::cout << "PASS: WAV/probe/PCM chunks, limits, cancellation, silence, corrupt/missing input and FFmpeg errors\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
