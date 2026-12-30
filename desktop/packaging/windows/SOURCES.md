# Сведения об исходном коде Windows-поставки

Этот ZIP собирается из TinyASR Desktop. Точные Git-ревизии, версии инструментов и SHA-256 файлов записываются в соседний `build-info-windows-x64.txt`. Приложение распространяется под AGPL-3.0-or-later; для использования JUCE вне условий AGPLv3 может потребоваться коммерческая лицензия JUCE.

- **TinyASR Desktop:** исходники каталогов `desktop/`, `docs/`, файлов `LICENSE`, `NOTICE.md` и зафиксированного submodule `tinyasr/`. GitHub Release должен содержать source archive с исходниками submodule и повторяемыми build/package scripts; upstream binary model packs исключены и загружаются отдельно по lock manifest.
- **TinyASR:** https://github.com/dkaraush/tinyasr.git; submodule-ревизия указана в `build-info-windows-x64.txt`. Статическая desktop-библиотека использует TinyASR C API без Python.
- **JUCE 9.0.7:** https://github.com/juce-framework/JUCE/releases/tag/9.0.7; URL и SHA-256 Windows archive указаны в `desktop/CMakeLists.txt` и `dependencies.lock.json`.
- **SQLite 3.51.1:** https://sqlite.org/2025/sqlite-amalgamation-3510100.zip; SHA-256 указан в lock manifest. SQLite находится в public domain.
- **FFmpeg/FFprobe:** статическая Windows essentials-сборка gyan.dev `2026-12-24-git-2e805fa820`, GPLv3. Исходный FFmpeg commit: https://github.com/FFmpeg/FFmpeg/commit/2e805fa820. Полная конфигурация сборки и список внешних библиотек сохранены в `licenses/FFmpeg.README.txt`; исходная страница сборок и archive URL указаны в lock manifest. Для распространения необходимо сохранять доступ к соответствующим исходникам FFmpeg и внешних библиотек согласно их лицензиям.
- **Модели:** `en-ru.tzf`, `silero_vad.onnx`, `tinypar.tpar` и `tinylid.bin`. Двухъязычная модель детерминированно создаётся из pinned upstream `en-ru-uk.tzf` скриптом `tools/subset_tzf.py`: удаляются украинская языковая строка, token block, output/embedding rows и pieces; RU/EN веса не меняются. Все SHA-256 указаны в build info. TinyASR и производная языковая модель сохраняют GPL-3.0-or-later с exception; Silero VAD сохраняет MIT.
- **Другие уведомления:** `TinyASRDesktop.AGPL-3.0.txt`, `NOTICE.md`, TinyASR/JUCE/FFmpeg/Silero VAD/SQLite notices находятся в `licenses/`.

Полный машиночитаемый список URL, версий и контрольных сумм: `licenses/dependencies.lock.json`.
