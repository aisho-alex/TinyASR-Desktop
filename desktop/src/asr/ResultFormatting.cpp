#include "asr/ResultFormatting.h"

#include <cmath>
#include <limits>

namespace desktop::asr
{
namespace
{
std::int64_t nonNegativeMilliseconds(double seconds) noexcept
{
    const auto value = seconds * 1000.0;
    if (! std::isfinite(value) || value <= 0.0)
        return 0;
    if (value >= static_cast<double>(std::numeric_limits<std::int64_t>::max()))
        return std::numeric_limits<std::int64_t>::max();
    return static_cast<std::int64_t>(std::llround(value));
}

std::int64_t nonNegativeWholeSeconds(double seconds) noexcept
{
    if (! std::isfinite(seconds) || seconds <= 0.0)
        return 0;
    if (seconds >= static_cast<double>(std::numeric_limits<std::int64_t>::max()))
        return std::numeric_limits<std::int64_t>::max();
    return static_cast<std::int64_t>(std::llround(seconds));
}
} // namespace

juce::String formatTimestamp(double seconds)
{
    const auto milliseconds = nonNegativeMilliseconds(seconds);
    const auto hours = static_cast<long long>(milliseconds / 3'600'000);
    const auto minutes = static_cast<long long>(milliseconds / 60'000 % 60);
    const auto secondsPart = static_cast<long long>(milliseconds / 1000 % 60);
    const auto millisPart = static_cast<long long>(milliseconds % 1000);
    if (hours > 0)
        return juce::String::formatted("%02lld:%02lld:%02lld.%03lld", hours, minutes, secondsPart, millisPart);
    return juce::String::formatted("%02lld:%02lld.%03lld", minutes, secondsPart, millisPart);
}

juce::String formatDuration(double seconds)
{
    const auto wholeSeconds = nonNegativeWholeSeconds(seconds);
    const auto hours = static_cast<long long>(wholeSeconds / 3600);
    const auto minutes = static_cast<long long>(wholeSeconds / 60 % 60);
    const auto remainingSeconds = static_cast<long long>(wholeSeconds % 60);
    if (hours > 0)
        return juce::String::formatted("%lld:%02lld:%02lld", hours, minutes, remainingSeconds);
    return juce::String::formatted("%lld:%02lld", minutes, remainingSeconds);
}

juce::String formatWordText(const Word& word)
{
    if (word.text == "\n")
        return "\\n";
    if (word.text == "\n\n")
        return "\\n\\n";
    return juce::String::fromUTF8(word.text.c_str());
}
} // namespace desktop::asr
