# TinyASR Desktop — developer build

C++/JUCE-оболочка находится на этапе 1 плана [`docs/UI_PLAN.md`](../docs/UI_PLAN.md). Сейчас реализованы главное окно и три раздела-заглушки; распознавание будет подключено на этапе 2.

## Требования сборки

- Linux x86_64;
- C++20 compiler, CMake 3.22+, Ninja, Git;
- development-пакеты ALSA, X11, Xext, Xinerama, Xrandr, Xcursor, FreeType, Fontconfig и OpenGL.

JUCE 9.0.7 автоматически скачивается CMake в `desktop/build/<тип>/_deps/`. URL и SHA-256 архива зафиксированы в `CMakeLists.txt`.

## Сборка и запуск

```bash
cd desktop
./build.sh Release
./run.sh Release
```

Debug-сборка:

```bash
./build.sh Debug
./run.sh Debug
```

Первый запуск сборки требует сети для загрузки JUCE. Повторная сборка использует уже распакованные исходники. Существующий Python CLI в корне проекта не требуется для desktop-приложения.
