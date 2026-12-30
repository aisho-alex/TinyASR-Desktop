#include "audio/Process.h"

#include "asr/AsrTypes.h"

#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char** environ;

namespace desktop::audio
{
namespace
{
void closeFd(int& fd) noexcept
{
    if (fd < 0)
        return;

    ::close(fd);
    fd = -1;
}

void setCloseOnExec(int fd)
{
    const auto flags = ::fcntl(fd, F_GETFD);
    if (flags < 0 || ::fcntl(fd, F_SETFD, flags | FD_CLOEXEC) != 0)
        throw asr::AsrError("Не удалось настроить pipe FFmpeg: " + std::string(std::strerror(errno)));
}

void createPipe(int descriptors[2])
{
    if (::pipe(descriptors) != 0)
        throw asr::AsrError("Не удалось создать pipe FFmpeg: " + std::string(std::strerror(errno)));

    try
    {
        setCloseOnExec(descriptors[0]);
        setCloseOnExec(descriptors[1]);
    }
    catch (...)
    {
        ::close(descriptors[0]);
        ::close(descriptors[1]);
        descriptors[0] = -1;
        descriptors[1] = -1;
        throw;
    }
}

int statusToExitCode(int status) noexcept
{
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);
    return -1;
}

class PosixProcess final : public Process
{
public:
    explicit PosixProcess(const std::vector<std::string>& arguments)
    {
        int outputPipe[2] = { -1, -1 };
        int errorPipe[2] = { -1, -1 };

        try
        {
            createPipe(outputPipe);
            createPipe(errorPipe);
        }
        catch (...)
        {
            if (outputPipe[0] >= 0)
            {
                ::close(outputPipe[0]);
                ::close(outputPipe[1]);
            }
            throw;
        }

        posix_spawn_file_actions_t actions;
        if (::posix_spawn_file_actions_init(&actions) != 0)
        {
            closeFd(outputPipe[0]);
            closeFd(outputPipe[1]);
            closeFd(errorPipe[0]);
            closeFd(errorPipe[1]);
            throw asr::AsrError("Не удалось подготовить запуск FFmpeg");
        }

        ::posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
        ::posix_spawn_file_actions_adddup2(&actions, outputPipe[1], STDOUT_FILENO);
        ::posix_spawn_file_actions_adddup2(&actions, errorPipe[1], STDERR_FILENO);
        ::posix_spawn_file_actions_addclose(&actions, outputPipe[0]);
        ::posix_spawn_file_actions_addclose(&actions, errorPipe[0]);
        ::posix_spawn_file_actions_addclose(&actions, outputPipe[1]);
        ::posix_spawn_file_actions_addclose(&actions, errorPipe[1]);

        std::vector<char*> argv;
        argv.reserve(arguments.size() + 1);
        for (const auto& argument : arguments)
            argv.push_back(const_cast<char*>(argument.c_str()));
        argv.push_back(nullptr);

        const auto spawnResult = ::posix_spawn(&pid, argv.front(), &actions, nullptr, argv.data(), environ);
        ::posix_spawn_file_actions_destroy(&actions);
        closeFd(outputPipe[1]);
        closeFd(errorPipe[1]);

        stdoutFd = outputPipe[0];
        stderrFd = errorPipe[0];

        if (spawnResult != 0)
        {
            closeFd(stdoutFd);
            closeFd(stderrFd);
            pid = -1;
            throw asr::AsrError("Не удалось запустить " + arguments.front() + ": "
                                + std::string(std::strerror(spawnResult)));
        }

        try
        {
            configureNonBlocking(stdoutFd);
            configureNonBlocking(stderrFd);
        }
        catch (...)
        {
            terminate();
            closeFd(stdoutFd);
            closeFd(stderrFd);
            throw;
        }
    }

    ~PosixProcess() override
    {
        terminate();
        closeFd(stdoutFd);
        closeFd(stderrFd);
    }

    void waitForOutput(std::chrono::milliseconds timeout) override
    {
        std::array<pollfd, 2> descriptors {};
        int count = 0;
        if (stdoutFd >= 0)
            descriptors[count++] = { stdoutFd, POLLIN, 0 };
        if (stderrFd >= 0)
            descriptors[count++] = { stderrFd, POLLIN, 0 };

        if (count == 0)
        {
            std::this_thread::sleep_for(timeout);
            return;
        }

        const auto result = ::poll(descriptors.data(), static_cast<nfds_t>(count), static_cast<int>(timeout.count()));
        if (result < 0 && errno != EINTR)
            throw asr::AsrError("Ошибка ожидания FFmpeg: " + std::string(std::strerror(errno)));
    }

    ProcessReadResult read(ProcessStream stream, char* destination, std::size_t capacity) override
    {
        if (destination == nullptr || capacity == 0)
            throw asr::AsrError("Некорректный буфер чтения FFmpeg");

        auto& fd = stream == ProcessStream::standardOutput ? stdoutFd : stderrFd;
        if (fd < 0)
            return { ProcessReadStatus::closed, 0 };

        const auto bytesRead = ::read(fd, destination, capacity);
        if (bytesRead > 0)
            return { ProcessReadStatus::data, static_cast<std::size_t>(bytesRead) };
        if (bytesRead == 0)
        {
            closeFd(fd);
            return { ProcessReadStatus::closed, 0 };
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
            return { ProcessReadStatus::wouldBlock, 0 };

        const auto message = std::string(std::strerror(errno));
        closeFd(fd);
        throw asr::AsrError("Ошибка чтения результата FFmpeg: " + message);
    }

    std::optional<int> tryWait() noexcept override
    {
        if (pid < 0)
            return exitCode;

        int status = 0;
        pid_t result = 0;
        do
        {
            result = ::waitpid(pid, &status, WNOHANG);
        } while (result < 0 && errno == EINTR);

        if (result == 0)
            return std::nullopt;
        if (result == pid)
        {
            exitCode = statusToExitCode(status);
            pid = -1;
        }
        else if (errno == ECHILD)
        {
            exitCode = -1;
            pid = -1;
        }

        return exitCode;
    }

    void terminate() noexcept override
    {
        if (pid < 0)
            return;

        if (tryWait().has_value())
            return;

        ::kill(pid, SIGTERM);
        for (int attempt = 0; attempt < 50 && pid >= 0; ++attempt)
        {
            if (tryWait().has_value())
                return;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        if (pid >= 0)
            ::kill(pid, SIGKILL);

        int status = 0;
        while (pid >= 0)
        {
            const auto result = ::waitpid(pid, &status, 0);
            if (result == pid)
            {
                exitCode = statusToExitCode(status);
                pid = -1;
            }
            else if (result < 0 && errno == EINTR)
            {
                continue;
            }
            else
            {
                pid = -1;
                exitCode = -1;
            }
        }
    }

private:
    static void configureNonBlocking(int fd)
    {
        const auto flags = ::fcntl(fd, F_GETFL);
        if (flags < 0 || ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) != 0)
            throw asr::AsrError("Не удалось настроить неблокирующее чтение FFmpeg");
    }

    pid_t pid = -1;
    int stdoutFd = -1;
    int stderrFd = -1;
    std::optional<int> exitCode;
};
} // namespace

std::unique_ptr<Process> createPlatformProcess(const std::vector<std::string>& arguments)
{
    return std::make_unique<PosixProcess>(arguments);
}
} // namespace desktop::audio
