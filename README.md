# Локальный TinyASR

Локальная транскрибация [TelegramMessenger/TinyASR](https://huggingface.co/TelegramMessenger/TinyASR) через официальную Rust/C-библиотеку и Python CLI. Сетевой доступ при транскрибации не нужен.

Установлен языковой пакет **en-ru-uk**: английский, русский и украинский. Инференс INT4 выполняется на CPU; CUDA, PyTorch и GPU не используются.

## Запуск

```bash
# Автоматически определить en/ru/uk по первым 30 секундам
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

В каталоге `desktop/` разрабатывается C++/JUCE-приложение. Детальный план находится в `docs/UI_PLAN.md`; реализованы файловая и микрофонная транскрибация, общий результат, SQLite-история, расширенные настройки, системная тема и локальные горячие клавиши. Smoke-тесты работают без Python.

```bash
./desktop/build.sh Release
./desktop/run.sh Release

# Автономный AppImage с моделями и FFmpeg
./desktop/package_appimage.sh Release
./dist/TinyASRDesktop-x86_64.AppImage

# Можно сразу открыть файл без native dialog
./dist/TinyASRDesktop-x86_64.AppImage --open /путь/к/аудио.mp3
```

## Структура

- `models/` — веса `.tzf`, Silero VAD, tinylid и tinypar; исходные `.gz` также сохранены;
- `.venv/` — изолированные Python-зависимости;
- `tinyasr/` — upstream-submodule официальной Rust-библиотеки;
- `patches/tinyasr-cdylib.patch` — локальное изменение для сборки `.so`;
- `tinyasr/target/release/` — результат сборки Rust;
- `lib/libtinyasr.so` — разделяемая библиотека, загружаемая CLI;
- `desktop/` — исходники и сборочные скрипты C++/JUCE-приложения;
- `docs/UI_PLAN.md` — детальный план desktop-разработки;
- `transcribe.py` — CLI на `ctypes` и NumPy;
- `download_models.sh` — докачка языковых пакетов с Hugging Face;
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
