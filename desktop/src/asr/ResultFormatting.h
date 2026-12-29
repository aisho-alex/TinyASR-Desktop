#pragma once

#include "asr/AsrTypes.h"

namespace desktop::asr
{
juce::String formatTimestamp(double seconds);
juce::String formatDuration(double seconds);
juce::String formatWordText(const Word& word);
} // namespace desktop::asr
