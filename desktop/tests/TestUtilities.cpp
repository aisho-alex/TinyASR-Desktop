#include "TestUtilities.h"

#include <cstdlib>
#include <stdexcept>
#include <utility>

#if JUCE_WINDOWS
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
    #include <shellapi.h>
#endif

namespace desktop::tests
{
namespace
{
std::optional<std::string> getEnvironment(const std::string& name)
{
#if JUCE_WINDOWS
    const auto wideName = juce::String(name).toWideCharPointer();
    const auto required = ::GetEnvironmentVariableW(wideName, nullptr, 0);
    if (required == 0)
        return std::nullopt;

    std::wstring value(static_cast<std::size_t>(required), L'\0');
    const auto written = ::GetEnvironmentVariableW(wideName, value.data(), required);
    if (written == 0 || written >= required)
        throw std::runtime_error("Не удалось прочитать Windows environment variable");
    value.resize(written);
    return juce::String(value.c_str()).toStdString();
#else
    if (const auto* value = std::getenv(name.c_str()))
        return std::string(value);
    return std::nullopt;
#endif
}

void setEnvironment(const std::string& name, const juce::String& value)
{
#if JUCE_WINDOWS
    if (! ::SetEnvironmentVariableW(juce::String(name).toWideCharPointer(), value.toWideCharPointer()))
        throw std::runtime_error("Не удалось установить Windows environment variable");
#else
    if (::setenv(name.c_str(), value.toRawUTF8(), 1) != 0)
        throw std::runtime_error("Не удалось установить environment variable");
#endif
}

void clearEnvironment(const std::string& name)
{
#if JUCE_WINDOWS
    if (! ::SetEnvironmentVariableW(juce::String(name).toWideCharPointer(), nullptr)
        && ::GetLastError() != ERROR_ENVVAR_NOT_FOUND)
        throw std::runtime_error("Не удалось очистить Windows environment variable");
#else
    if (::unsetenv(name.c_str()) != 0)
        throw std::runtime_error("Не удалось очистить environment variable");
#endif
}
} // namespace

ConsoleArguments::ConsoleArguments()
{
#if JUCE_WINDOWS
    int count = 0;
    const auto arguments = ::CommandLineToArgvW(::GetCommandLineW(), &count);
    if (arguments == nullptr)
        throw std::runtime_error("Не удалось разобрать Unicode command line");

    try
    {
        for (int index = 0; index < count; ++index)
            values.emplace_back(juce::String(arguments[index]).toStdString());
    }
    catch (...)
    {
        ::LocalFree(arguments);
        throw;
    }
    ::LocalFree(arguments);
#endif

    pointers.reserve(values.size() + 1);
    for (auto& value : values)
        pointers.push_back(value.data());
    pointers.push_back(nullptr);
}

int ConsoleArguments::count() const noexcept
{
    return static_cast<int>(values.size());
}

char** ConsoleArguments::argv() const noexcept
{
    return pointers.data();
}

EnvironmentGuard::EnvironmentGuard(std::string variableName)
    : name(std::move(variableName)), previous(getEnvironment(name))
{
}

EnvironmentGuard::~EnvironmentGuard()
{
    try
    {
        if (previous.has_value())
            setEnvironment(name, juce::String::fromUTF8(previous->c_str()));
        else
            clearEnvironment(name);
    }
    catch (...)
    {
    }
}

void EnvironmentGuard::set(const juce::String& value)
{
    setEnvironment(name, value);
}

void EnvironmentGuard::clear()
{
    clearEnvironment(name);
}
} // namespace desktop::tests
