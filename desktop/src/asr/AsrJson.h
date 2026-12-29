#pragma once

#include "asr/AsrTypes.h"

namespace desktop::asr
{
std::vector<Word> parseWordsJson(const char* json);
TranscriptionResult parseTranscriptionResultJson(const char* json);
std::vector<StreamingEvent> parseStreamingEventsJson(const char* json);
} // namespace desktop::asr
