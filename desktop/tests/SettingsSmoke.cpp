#include "settings/SettingsStore.h"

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
        const juce::File file("/tmp/opencode/tinyasr-settings-smoke.properties");
        file.replaceWithText(
            "<?xml version=\"1.0\"?><PROPERTIES>"
            "<VALUE name=\"asr.beam\" val=\"999\"/>"
            "<VALUE name=\"asr.threads\" val=\"0\"/>"
            "<VALUE name=\"asr.paragraphs\" val=\"0\"/>"
            "<VALUE name=\"context.score\" val=\"99\"/>"
            "<VALUE name=\"context.title\" val=\"" + juce::String::repeatedString("x", 300) + "\"/>"
            "</PROPERTIES>");
        setenv("TINYASR_SETTINGS_FILE", file.getFullPathName().toRawUTF8(), 1);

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
