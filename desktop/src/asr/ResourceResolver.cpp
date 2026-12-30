#include "asr/ResourceResolver.h"

namespace desktop::asr
{
namespace
{
bool hasCoreResources(const juce::File& directory)
{
    return directory.getChildFile("en-ru-uk.tzf").existsAsFile()
        && directory.getChildFile("silero_vad.onnx").existsAsFile();
}

void validateFile(const juce::File& file, const char* description)
{
    if (! file.existsAsFile() || file.getSize() <= 0)
        throw AsrError(std::string(description) + " не найден или пуст: " + file.getFullPathName().toStdString());
}
} // namespace

ModelResources ResourceResolver::fromDirectory(const juce::File& directory)
{
    return {
        directory.getChildFile("en-ru-uk.tzf"),
        directory.getChildFile("silero_vad.onnx"),
        directory.getChildFile("tinypar.tpar"),
        directory.getChildFile("tinylid.bin")
    };
}

void ModelResources::validate(bool requireParagraphs, bool requireLanguageIdentifier) const
{
    validateFile(model, "Файл модели");
    validateFile(vad, "Файл Silero VAD");
    if (requireParagraphs)
        validateFile(paragraphs, "Файл tinypar");
    if (requireLanguageIdentifier)
        validateFile(languageIdentifier, "Файл tinylid");
}

ModelResources ResourceResolver::resolve()
{
    return resolveForExecutable(juce::File::getSpecialLocation(juce::File::currentExecutableFile));
}

ModelResources ResourceResolver::resolveForExecutable(const juce::File& executable)
{
    const auto overrideDirectory = juce::SystemStats::getEnvironmentVariable("TINYASR_MODELS_DIR", {});
    if (overrideDirectory.isNotEmpty())
        return fromDirectory(juce::File(overrideDirectory));

#if JUCE_WINDOWS
    const auto windowsBundled = executable.getParentDirectory().getChildFile("models");
    if (hasCoreResources(windowsBundled))
        return fromDirectory(windowsBundled);
#endif

    const auto bundled = executable.getParentDirectory().getChildFile("../share/tinyasr-desktop/models");
    if (hasCoreResources(bundled))
        return fromDirectory(bundled);

    auto directory = executable.getParentDirectory();
    for (int depth = 0; depth < 10; ++depth)
    {
        const auto candidate = directory.getChildFile("models");
        if (hasCoreResources(candidate))
            return fromDirectory(candidate);

        const auto parent = directory.getParentDirectory();
        if (parent == directory)
            break;
        directory = parent;
    }

    throw AsrError("Не найден каталог встроенных моделей. Проверьте комплект приложения "
                   "или задайте TINYASR_MODELS_DIR.");
}
} // namespace desktop::asr
