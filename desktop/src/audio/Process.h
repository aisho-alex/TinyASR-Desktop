#pragma once

#include <optional>
#include <string>
#include <vector>

#include <sys/types.h>

namespace desktop::audio
{
class Process final
{
public:
    explicit Process(const std::vector<std::string>& arguments);
    ~Process();

    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;

    int getStdoutFd() const noexcept;
    int getStderrFd() const noexcept;
    void closeStdout() noexcept;
    void closeStderr() noexcept;

    std::optional<int> tryWait() noexcept;
    void terminate() noexcept;

private:
    pid_t pid = -1;
    int stdoutFd = -1;
    int stderrFd = -1;
    std::optional<int> exitCode;
};
} // namespace desktop::audio
