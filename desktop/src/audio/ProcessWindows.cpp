#include "audio/Process.h"

#include "asr/AsrTypes.h"

#ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
    #define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace desktop::audio
{
namespace
{
constexpr std::size_t readerChunkSize = 16 * 1024;
constexpr std::size_t maximumQueuedBytes = 1024 * 1024;

void closeHandle(HANDLE& handle) noexcept
{
    if (handle == nullptr || handle == INVALID_HANDLE_VALUE)
        return;

    ::CloseHandle(handle);
    handle = nullptr;
}

std::string windowsError(DWORD code) noexcept
{
    return std::system_category().message(static_cast<int>(code));
}

std::wstring toWide(const std::string& value)
{
    if (value.empty())
        return {};

    const auto size = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                            static_cast<int>(value.size()), nullptr, 0);
    if (size <= 0)
        throw asr::AsrError("Путь FFmpeg содержит некорректный UTF-8");

    std::wstring result(static_cast<std::size_t>(size), L'\0');
    if (::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()),
                              result.data(), size) != size)
        throw asr::AsrError("Не удалось преобразовать путь FFmpeg в UTF-16");
    return result;
}

std::wstring quoteArgument(const std::wstring& argument)
{
    std::wstring result;
    result.reserve(argument.size() + 2);
    result.push_back(L'"');

    std::size_t backslashes = 0;
    for (const auto character : argument)
    {
        if (character == L'\\')
        {
            ++backslashes;
            continue;
        }

        if (character == L'"')
        {
            result.append(backslashes * 2 + 1, L'\\');
            result.push_back(L'"');
        }
        else
        {
            result.append(backslashes, L'\\');
            result.push_back(character);
        }
        backslashes = 0;
    }

    result.append(backslashes * 2, L'\\');
    result.push_back(L'"');
    return result;
}

class StartupInfo final
{
public:
    StartupInfo(HANDLE input, HANDLE output, HANDLE error)
        : handles { input, output, error }
    {
        info.StartupInfo.cb = sizeof(info);
        info.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        info.StartupInfo.hStdInput = input;
        info.StartupInfo.hStdOutput = output;
        info.StartupInfo.hStdError = error;

        SIZE_T size = 0;
        ::InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        if (size == 0)
            throw asr::AsrError("Не удалось подготовить список наследуемых handles FFmpeg");
        storage.resize((size + sizeof(std::uintptr_t) - 1) / sizeof(std::uintptr_t));
        list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if (! ::InitializeProcThreadAttributeList(list, 1, 0, &size))
            throw asr::AsrError("Не удалось создать список наследуемых handles FFmpeg: "
                                + windowsError(::GetLastError()));
        if (! ::UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                          handles, sizeof(handles), nullptr, nullptr))
        {
            const auto code = ::GetLastError();
            ::DeleteProcThreadAttributeList(list);
            list = nullptr;
            throw asr::AsrError("Не удалось ограничить наследуемые handles FFmpeg: " + windowsError(code));
        }
    }

    ~StartupInfo()
    {
        if (list != nullptr)
            ::DeleteProcThreadAttributeList(list);
    }

    STARTUPINFOW& startupInfo() noexcept { return info.StartupInfo; }

private:
    STARTUPINFOEXW info {};
    HANDLE handles[3];
    std::vector<std::uintptr_t> storage;
    LPPROC_THREAD_ATTRIBUTE_LIST list = nullptr;
};

class WindowsProcess final : public Process
{
public:
    explicit WindowsProcess(const std::vector<std::string>& arguments)
    {
        HANDLE outputWrite = nullptr;
        HANDLE errorWrite = nullptr;
        HANDLE nullInput = nullptr;

        try
        {
            createOutputPipe(outputChannel, outputWrite);
            createOutputPipe(errorChannel, errorWrite);
            nullInput = openNullInput();

            const auto executable = toWide(arguments.front());
            std::wstring command;
            for (const auto& argument : arguments)
            {
                if (! command.empty())
                    command.push_back(L' ');
                command += quoteArgument(toWide(argument));
            }
            std::vector<wchar_t> writableCommand(command.begin(), command.end());
            writableCommand.push_back(L'\0');

            StartupInfo startup(nullInput, outputWrite, errorWrite);
            PROCESS_INFORMATION processInfo {};
            const auto created = ::CreateProcessW(executable.c_str(), writableCommand.data(), nullptr, nullptr, TRUE,
                                                  EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW
                                                      | CREATE_UNICODE_ENVIRONMENT,
                                                  nullptr, nullptr, &startup.startupInfo(), &processInfo);
            if (! created)
            {
                const auto code = ::GetLastError();
                throw asr::AsrError("Не удалось запустить " + arguments.front() + ": " + windowsError(code));
            }

            process = processInfo.hProcess;
            closeHandle(processInfo.hThread);
            closeHandle(outputWrite);
            closeHandle(errorWrite);
            closeHandle(nullInput);

            shutdownEvent = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (shutdownEvent == nullptr)
                throw asr::AsrError("Не удалось создать shutdown event FFmpeg: " + windowsError(::GetLastError()));

            outputChannel.reader = std::thread([this] { readPipe(outputChannel); });
            try
            {
                errorChannel.reader = std::thread([this] { readPipe(errorChannel); });
            }
            catch (...)
            {
                terminate();
                closeChannels();
                if (outputChannel.reader.joinable())
                    outputChannel.reader.join();
                throw;
            }
        }
        catch (...)
        {
            closeHandle(outputWrite);
            closeHandle(errorWrite);
            closeHandle(nullInput);
            terminate();
            closeChannels();
            joinReaders();
            throw;
        }
    }

    ~WindowsProcess() override
    {
        terminate();
        closeChannels();
        joinReaders();
    }

    void waitForOutput(std::chrono::milliseconds timeout) override
    {
        std::unique_lock lock(mutex);
        outputAvailable.wait_for(lock, timeout, [this] { return hasReadableData(outputChannel) || hasReadableData(errorChannel); });
    }

    ProcessReadResult read(ProcessStream stream, char* destination, std::size_t capacity) override
    {
        if (destination == nullptr || capacity == 0)
            throw asr::AsrError("Некорректный буфер чтения FFmpeg");

        auto& channel = stream == ProcessStream::standardOutput ? outputChannel : errorChannel;
        std::unique_lock lock(mutex);

        if (! channel.chunks.empty())
        {
            auto& chunk = channel.chunks.front();
            const auto count = std::min(capacity, chunk.size());
            std::copy_n(chunk.begin(), static_cast<std::ptrdiff_t>(count), destination);
            if (count == chunk.size())
            {
                channel.chunks.pop_front();
            }
            else
            {
                chunk.erase(chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(count));
            }
            channel.queuedBytes -= count;
            outputConsumed.notify_all();
            return { ProcessReadStatus::data, count };
        }

        if (! channel.error.empty())
        {
            const auto message = channel.error;
            channel.error.clear();
            throw asr::AsrError(message);
        }
        if (channel.eof)
            return { ProcessReadStatus::closed, 0 };
        return { ProcessReadStatus::wouldBlock, 0 };
    }

    std::optional<int> tryWait() noexcept override
    {
        if (process == nullptr)
            return exitCode;

        const auto waitResult = ::WaitForSingleObject(process, 0);
        if (waitResult == WAIT_TIMEOUT)
            return std::nullopt;
        if (waitResult != WAIT_OBJECT_0)
        {
            exitCode = -1;
            closeHandle(process);
            return exitCode;
        }

        DWORD code = 0;
        exitCode = ::GetExitCodeProcess(process, &code) ? static_cast<int>(code) : -1;
        closeHandle(process);
        return exitCode;
    }

    void terminate() noexcept override
    {
        if (process == nullptr)
            return;
        if (tryWait().has_value())
            return;

        ::TerminateProcess(process, 1);
        if (::WaitForSingleObject(process, 5000) == WAIT_OBJECT_0)
        {
            DWORD code = 0;
            exitCode = ::GetExitCodeProcess(process, &code) ? static_cast<int>(code) : -1;
        }
        else
        {
            exitCode = -1;
        }
        closeHandle(process);
        outputAvailable.notify_all();
    }

private:
    struct Channel
    {
        HANDLE readHandle = nullptr;
        std::deque<std::vector<char>> chunks;
        std::size_t queuedBytes = 0;
        bool eof = false;
        bool closing = false;
        std::string error;
        std::thread reader;
    };

    static SECURITY_ATTRIBUTES inheritableAttributes() noexcept
    {
        SECURITY_ATTRIBUTES attributes {};
        attributes.nLength = sizeof(attributes);
        attributes.bInheritHandle = TRUE;
        return attributes;
    }

    static void createOutputPipe(Channel& channel, HANDLE& childWrite)
    {
        auto attributes = inheritableAttributes();
        if (! ::CreatePipe(&channel.readHandle, &childWrite, &attributes, 0))
            throw asr::AsrError("Не удалось создать pipe FFmpeg: " + windowsError(::GetLastError()));
        if (! ::SetHandleInformation(channel.readHandle, HANDLE_FLAG_INHERIT, 0))
        {
            const auto code = ::GetLastError();
            closeHandle(channel.readHandle);
            closeHandle(childWrite);
            throw asr::AsrError("Не удалось настроить pipe FFmpeg: " + windowsError(code));
        }
    }

    static HANDLE openNullInput()
    {
        auto attributes = inheritableAttributes();
        HANDLE handle = ::CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &attributes,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE)
            throw asr::AsrError("Не удалось открыть NUL для FFmpeg: " + windowsError(::GetLastError()));
        return handle;
    }

    static bool hasReadableData(const Channel& channel) noexcept
    {
        return ! channel.chunks.empty() || channel.eof || channel.closing || ! channel.error.empty();
    }

    void readPipe(Channel& channel) noexcept
    {
        std::array<char, readerChunkSize> buffer {};
        for (;;)
        {
            {
                std::unique_lock lock(mutex);
                if (channel.closing)
                    break;
            }

            DWORD available = 0;
            if (! ::PeekNamedPipe(channel.readHandle, nullptr, 0, nullptr, &available, nullptr))
            {
                const auto code = ::GetLastError();
                std::unique_lock lock(mutex);
                if (code != ERROR_BROKEN_PIPE && code != ERROR_INVALID_HANDLE && ! channel.closing)
                    channel.error = "Ошибка чтения результата FFmpeg: " + windowsError(code);
                break;
            }
            if (available == 0)
            {
                const auto waitResult = ::WaitForSingleObject(shutdownEvent, 20);
                if (waitResult == WAIT_OBJECT_0)
                    break;
                if (waitResult == WAIT_FAILED)
                {
                    std::unique_lock lock(mutex);
                    channel.error = "Ошибка ожидания завершения FFmpeg: " + windowsError(::GetLastError());
                    break;
                }
                continue;
            }

            DWORD bytesRead = 0;
            const auto requested = std::min<std::size_t>(available, buffer.size());
            const auto succeeded = ::ReadFile(channel.readHandle, buffer.data(), static_cast<DWORD>(requested),
                                              &bytesRead, nullptr);
            if (! succeeded || bytesRead == 0)
            {
                const auto code = ::GetLastError();
                std::unique_lock lock(mutex);
                if (! succeeded && code != ERROR_BROKEN_PIPE && ! channel.closing)
                    channel.error = "Ошибка чтения результата FFmpeg: " + windowsError(code);
                break;
            }

            std::unique_lock lock(mutex);
            outputConsumed.wait(lock, [this, &channel] {
                return channel.closing || channel.queuedBytes < maximumQueuedBytes;
            });
            if (channel.closing)
                break;

            try
            {
                channel.chunks.emplace_back(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(bytesRead));
                channel.queuedBytes += bytesRead;
            }
            catch (...)
            {
                channel.error = "Недостаточно памяти для результата FFmpeg";
                break;
            }
            outputAvailable.notify_all();
        }

        {
            std::unique_lock lock(mutex);
            channel.eof = true;
            closeHandle(channel.readHandle);
        }
        outputAvailable.notify_all();
        outputConsumed.notify_all();
    }

    void closeChannels() noexcept
    {
        {
            std::unique_lock lock(mutex);
            outputChannel.closing = true;
            errorChannel.closing = true;
        }
        if (shutdownEvent != nullptr)
            ::SetEvent(shutdownEvent);
        outputAvailable.notify_all();
        outputConsumed.notify_all();
    }

    void joinReaders() noexcept
    {
        if (outputChannel.reader.joinable())
            outputChannel.reader.join();
        if (errorChannel.reader.joinable())
            errorChannel.reader.join();
        closeHandle(outputChannel.readHandle);
        closeHandle(errorChannel.readHandle);
        closeHandle(shutdownEvent);
    }

    HANDLE process = nullptr;
    HANDLE shutdownEvent = nullptr;
    std::optional<int> exitCode;
    Channel outputChannel;
    Channel errorChannel;
    std::mutex mutex;
    std::condition_variable outputAvailable;
    std::condition_variable outputConsumed;
};
} // namespace

std::unique_ptr<Process> createPlatformProcess(const std::vector<std::string>& arguments)
{
    return std::make_unique<WindowsProcess>(arguments);
}
} // namespace desktop::audio
