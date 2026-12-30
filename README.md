# Локальный TinyASR

**Русский** | [English](README_EN.md)

Локальная транскрибация [TelegramMessenger/TinyASR](https://huggingface.co/TelegramMessenger/TinyASR) через официальную Rust/C-библиотеку: отдельный Python CLI и автономное C++/JUCE-приложение TinyASR Desktop. Сетевой доступ при транскрибации не нужен.

Установлен языковой пакет **en-ru**: английский и русский. Инференс INT4 выполняется на CPU; CUDA, PyTorch и GPU не используются.

## Запуск

```bash
# Автоматически определить en/ru по первым 30 секундам
.venv/bin/python transcribe.py /путь/к/аудио.mp3

# Явно указать русский язык
.venv/bin/python transcribe.py voice.ogg --language ru

# Сохранить текст
.venv/bin/python transcribe.py voice.wav -l ru -o result.txt

# JSON с таймкодами слов
.venv/bin/python transcribe.py voice.m4a -l ru --json -o result.json
```

FFmpeg позволяет передавать WAV, MP3, M4A, OGG, FLAC, а также видео с аудиодорожкой. Аудио автоматически преобразуется в mono float32 16 kHz.

Дополнительные параметры:

- `--beam 1` — быстрый greedy-режим; по умолчанию используется более точный `--beam 4`;
- `--threads N` — число потоков CPU, по умолчанию до 4;
- `--no-paragraphs` — отключить разбивку текста моделью tinypar;
- `--title`, `--description`, `--caption` — контекст для улучшения распознавания имён и терминов;
- `--model`, `--models-dir`, `--library` — нестандартные пути к компонентам.

Полная справка:

```bash
.venv/bin/python transcribe.py --help
```

## TinyASR Desktop

В каталоге `desktop/` находится готовое C++/JUCE-приложение: файловая и микрофонная транскрибация, общий результат с TXT/JSON-экспортом, SQLite-история, расширенные настройки, системная тема и локальные горячие клавиши. Desktop использует TinyASR C API напрямую: Python, `.venv` и `transcribe.py` в его runtime и AppImage не входят. CLI остаётся самостоятельным инструментом.

```bash
./desktop/build.sh Release
./desktop/run.sh Release

# Автономный AppImage с моделями и FFmpeg
./desktop/package_appimage.sh Release
./dist/TinyASRDesktop-x86_64.AppImage

# Можно сразу открыть файл без native dialog
./dist/TinyASRDesktop-x86_64.AppImage --open /путь/к/аудио.mp3
```

### Windows 10/11 x64

Добавлена нативная MSVC/Rust-сборка и упаковка в автономный ZIP. Опубликован [Release v0.1.0 с en-ru](https://github.com/aisho-alex/TinyASR-Desktop/releases/tag/v0.1.0); [Windows CI](https://github.com/aisho-alex/TinyASR-Desktop/actions/runs/52742781961) подтвердил build, полный CTest и package smoke. Ручной GUI/WASAPI checklist ещё не выполнен.

```powershell
# MSVC 2022, CMake, Rust 1.96.0, 7-Zip и Python 3 должны быть установлены
rustup default 1.96.0
rustup target add x86_64-pc-windows-msvc

./desktop/build_windows.ps1 -BuildType Release
./desktop/test_windows.ps1 -BuildType Release
./desktop/package_windows.ps1 -BuildType Release -SkipBuild
./desktop/test_windows_package.ps1 -PackageZip ./dist/TinyASRDesktop-0.1.0-windows-x64.zip
```

ZIP содержит `TinyASRDesktop.exe`, FFmpeg/FFprobe, модели и лицензии. Python и сеть во время работы приложения не требуются. Публичные ZIP не подписываются Authenticode, поэтому SmartScreen может показать предупреждение. GitHub Actions создаёт Release автоматически для тега `v<версия>`.

```text
TinyASRDesktop.exe --open C:\путь\к\аудио.mp3
```

Зависимости, configure/build/test/package, архитектура потоков, форматы данных и воспроизводимая сборка описаны в [`desktop/README.md`](desktop/README.md). Автоматические и ручные проверки — в [`desktop/TESTING.md`](desktop/TESTING.md). Готовый образ и его метаданные находятся в `dist/`:

- `TinyASRDesktop-x86_64.AppImage` — исполняемый автономный образ Linux x86_64;
- `SHA256SUMS.txt` — контрольная сумма, проверяется командой `cd dist && sha256sum -c SHA256SUMS.txt`;
- `build-info.txt` — ревизии, версии инструментов и SHA-256 встроенных моделей.

История и настройки пользователя по умолчанию находятся соответственно в `~/.local/share/TinyASR/` и `~/.config/TinyASR/` на Linux; на Windows используются `%LOCALAPPDATA%\TinyASR\history.sqlite3` и `%APPDATA%\TinyASR\settings.properties`. Резервное копирование и удаление описаны в desktop-документации.

## Структура

- `models/` — веса `.tzf`, Silero VAD, tinylid и tinypar; `en-ru.tzf` детерминированно создаётся из pinned upstream `en-ru-uk` скриптом `tools/subset_tzf.py`; исходные `.gz` вспомогательных моделей также сохранены;
- `.venv/` — изолированные Python-зависимости;
- `tinyasr/` — upstream-submodule официальной Rust-библиотеки;
- `patches/tinyasr-cdylib.patch` — локальное изменение для сборки `.so`;
- `tinyasr/target/release/` — результат сборки Rust;
- `lib/libtinyasr.so` — разделяемая библиотека, загружаемая CLI;
- `desktop/` — исходники и сборочные скрипты C++/JUCE-приложения;
- `desktop/packaging/windows/` — lock manifest, зависимости и лицензии Windows ZIP;
- `.github/workflows/windows.yml` — Windows build/test/package и автоматический tag Release;
- `docs/UI_PLAN.md` — детальный план desktop-разработки;
- `transcribe.py` — CLI на `ctypes` и NumPy;
- `download_models.sh` — докачка языковых пакетов с Hugging Face и генерация `en-ru`;
- `tools/subset_tzf.py` — удаление языковых token blocks/rows из TZF без изменения квантованных весов;
- `requirements.txt` — зафиксированные версии Python-пакетов.

## Другие языки

Например, для французского и немецкого:

```bash
./download_models.sh fr-de
.venv/bin/python transcribe.py audio.mp3 --model models/fr-de.tzf --language de
```

Имя пакета должно совпадать с именем файла в [каталоге моделей](https://huggingface.co/TelegramMessenger/TinyASR/tree/main/models). Для каждой транскрибации выбирается один язык. В режиме `--language auto` tinylid выбирает только среди языков загруженного `.tzf`-пакета.

## Пересборка библиотеки

Для запуска нужны только уже собранная `lib/libtinyasr.so`, `.venv` и системный FFmpeg. Для пересборки дополнительно нужны Rust/Cargo:

```bash
cd tinyasr
cargo build --release --features c-api
cp target/release/libtinyasr.so ../lib/libtinyasr.so
cd ..
```

В локальном `tinyasr/Cargo.toml` к типам сборки добавлен `cdylib`, поскольку upstream по умолчанию собирает только статическую библиотеку. Изменение сохранено в `patches/tinyasr-cdylib.patch`; после чистого checkout submodule его можно применить командой `cd tinyasr && git apply ../patches/tinyasr-cdylib.patch`.

Переустановка Python-зависимостей:

```bash
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
```

## Лицензии

Код этого проекта распространяется по **AGPL-3.0-or-later**; полный текст находится в `LICENSE`. Это совместимо с TinyASR под GPL-3.0-or-later благодаря разделу 13 GPLv3 и с open-source вариантом JUCE 9 под AGPLv3.

TinyASR и его модели сохраняют GPL-3.0-or-later с дополнительным разрешением для app stores. JUCE сохраняет AGPLv3 либо коммерческую лицензию. Сторонние компоненты не перелицензируются; подробности находятся в `NOTICE.md`, `tinyasr/LICENSE` и `tinyasr/LICENSE-EXCEPTION.md`. При распространении приложения необходимо соблюдать условия всех компонентов и предоставлять соответствующий исходный код.
