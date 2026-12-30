#include "audio/Process.h"

#include "asr/AsrTypes.h"

namespace desktop::audio
{
std::unique_ptr<Process> createPlatformProcess(const std::vector<std::string>& arguments);

std::unique_ptr<Process> Process::create(const std::vector<std::string>& arguments)
{
    if (arguments.empty() || arguments.front().empty())
        throw asr::AsrError("Не указан исполняемый файл процесса");

    return createPlatformProcess(arguments);
}
} // namespace desktop::audio
