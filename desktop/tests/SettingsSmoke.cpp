#include "settings/SettingsStore.h"
#include "TestUtilities.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
void require(bool condition, const char* message)
{
    if (! condition)
        throw std::runtime_error(message);
}
} // namespace

int main()
{
    try
    {
        desktop::tests::EnvironmentGuard settingsEnvironment("TINYASR_SETTINGS_FILE");
        const auto overridePath = juce::SystemStats::getEnvironmentVariable("TINYASR_SETTINGS_FILE", {});
        const auto file = overridePath.isNotEmpty()
                              ? juce::File::getCurrentWorkingDirectory().getChildFile(overridePath)
                              : juce::File::getSpecialLocation(juce::File::tempDirectory)
                                    .getChildFile("tinyasr-settings-smoke.properties");
        file.getParentDirectory().createDirectory();
        file.replaceWithText(
            "<?xml version=\"1.0\"?><PROPERTIES>"
            "<VALUE name=\"asr.beam\" val=\"999\"/>"
            "<VALUE name=\"asr.threads\" val=\"0\"/>"
            "<VALUE name=\"asr.paragraphs\" val=\"0\"/>"
            "<VALUE name=\"context.score\" val=\"99\"/>"
            "<VALUE name=\"context.title\" val=\"" + juce::String::repeatedString("x", 300) + "\"/>"
            "</PROPERTIES>");
        settingsEnvironment.set(file.getFullPathName());

        desktop::settings::Store store;
        auto settings = store.load();
        require(settings.beam == 4, "Некорректный beam не восстановлен");
        require(settings.threads == desktop::asr::AsrModelSettings::defaultThreadCount(),
                "Некорректные потоки не восстановлены");
        require(! settings.paragraphs, "Флаг tinypar не прочитан");
        require(std::abs(settings.contextScore - 1.5F) < 1.0e-6F, "Некорректный context score не восстановлен");
        require(settings.title.length() == 256, "Длина контекста не ограничена");

        settings.beam = 0;
        settings.threads = 999;
        settings.contextScore = std::numeric_limits<float>::quiet_NaN();
        require(store.save(settings), "Не удалось сохранить настройки");
        const auto clamped = store.load();
        require(clamped.beam == 1, "Beam не ограничен снизу");
        require(clamped.threads == 64, "Потоки не ограничены сверху");
        require(std::abs(clamped.contextScore - 1.5F) < 1.0e-6F, "NaN context score не восстановлен");

        auto unicode = clamped;
        unicode.title = juce::String(u8"Заголовок ✓");
        unicode.description = juce::String(u8"Строка 1\nСтрока 2");
        unicode.caption = juce::String(u8"Подпись");
        unicode.paragraphs = true;
        require(store.save(unicode), "Не удалось сохранить Unicode-настройки");
        const auto restored = store.load();
        require(restored.title == unicode.title && restored.description == unicode.description
                    && restored.caption == unicode.caption && restored.paragraphs,
                "Unicode/переносы/флаги не пережили сохранение настроек");
        require(store.isValid(), "Файл настроек после сохранения невалиден");

        file.replaceWithText("not a valid properties file");
        desktop::settings::Store corrupted;
        const auto defaults = corrupted.load();
        require(defaults.beam == 4 && std::abs(defaults.contextScore - 1.5F) < 1.0e-6F,
                "Повреждённый XML не привёл к безопасным значениям");

        file.deleteFile();
        std::cout << "PASS: settings validation, clamping and corrupted file fallback\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
