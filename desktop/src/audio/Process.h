#pragma once

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace desktop::audio
{
enum class ProcessStream
{
    standardOutput,
    standardError
};

enum class ProcessReadStatus
{
    data,
    closed,
    wouldBlock
};

struct ProcessReadResult
{
    ProcessReadStatus status = ProcessReadStatus::wouldBlock;
    std::size_t size = 0;
};

class Process
{
public:
    static std::unique_ptr<Process> create(const std::vector<std::string>& arguments);

    Process() = default;
    virtual ~Process() = default;

    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;

    virtual void waitForOutput(std::chrono::milliseconds timeout) = 0;
    virtual ProcessReadResult read(ProcessStream stream, char* destination, std::size_t capacity) = 0;
    virtual std::optional<int> tryWait() noexcept = 0;
    virtual void terminate() noexcept = 0;
};
} // namespace desktop::audio
