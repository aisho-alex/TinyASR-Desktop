#pragma once

#include "asr/AsrTypes.h"

#include <functional>
#include <optional>
#include <span>

namespace desktop::audio
{
using CancellationCallback = std::function<bool()>;
using PcmCallback = std::function<void(std::span<const float>)>;

struct MediaTools
{
    juce::File ffmpeg;
    juce::File ffprobe;

    static MediaTools resolve();
    static MediaTools resolveForExecutable(const juce::File& executable);
};

class AudioDecoder final
{
public:
    AudioDecoder();
    explicit AudioDecoder(MediaTools tools);

    std::optional<double> probeDuration(const juce::File& input,
                                        CancellationCallback shouldCancel = {}) const;
    void decode(const juce::File& input, std::optional<double> maxSeconds,
                PcmCallback onPcm, CancellationCallback shouldCancel = {}) const;

    const MediaTools& getTools() const noexcept;

private:
    MediaTools tools;
};
} // namespace desktop::audio
