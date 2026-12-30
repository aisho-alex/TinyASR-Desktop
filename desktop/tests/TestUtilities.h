#pragma once

#include <juce_core/juce_core.h>

#include <optional>
#include <string>
#include <vector>

namespace desktop::tests
{
class ConsoleArguments final
{
public:
    ConsoleArguments();

    ConsoleArguments(const ConsoleArguments&) = delete;
    ConsoleArguments& operator=(const ConsoleArguments&) = delete;

    int count() const noexcept;
    char** argv() const noexcept;

private:
    std::vector<std::string> values;
    mutable std::vector<char*> pointers;
};

class EnvironmentGuard final
{
public:
    explicit EnvironmentGuard(std::string variableName);
    ~EnvironmentGuard();

    EnvironmentGuard(const EnvironmentGuard&) = delete;
    EnvironmentGuard& operator=(const EnvironmentGuard&) = delete;

    void set(const juce::String& value);
    void clear();

private:
    std::string name;
    std::optional<std::string> previous;
};
} // namespace desktop::tests
