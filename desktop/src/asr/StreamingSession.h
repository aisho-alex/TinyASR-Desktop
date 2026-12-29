#pragma once

#include "asr/AsrModel.h"

#include <span>

namespace desktop::asr
{
struct StreamingOptions
{
    std::uint32_t beam = 4;
    bool lowCpu = false;
    std::string title;
    std::string description;
    std::string caption;
    float contextScore = 1.5F;
};

class StreamingSession final
{
public:
    StreamingSession(const AsrModel& model, std::string language, StreamingOptions options = {},
                     double (*clock)(void) = nullptr);

    StreamingSession(const StreamingSession&) = delete;
    StreamingSession& operator=(const StreamingSession&) = delete;

    std::vector<StreamingEvent> push(std::span<const float> pcm);
    std::vector<StreamingEvent> finish();
    const std::string& getLanguage() const noexcept;

private:
    struct Deleter
    {
        void operator()(::tinyasr_session* value) const noexcept;
    };

    std::unique_ptr<::tinyasr_session, Deleter> handle;
    std::string language;
    bool finished = false;
};
} // namespace desktop::asr
