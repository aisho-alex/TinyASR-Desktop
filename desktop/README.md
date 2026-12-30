# TinyASR Desktop

Готовое локальное C++/JUCE-приложение и его developer build. Выполнены все этапы [`docs/UI_PLAN.md`](../docs/UI_PLAN.md): C++-интеграция TinyASR, FFmpeg worker, разделы «Файл» и «Микрофон», общий результат, SQLite-история, настройки, системная тема, горячие клавиши, автономный AppImage, комплексная стабилизация и финальная проверка поставки.

## Требования сборки

### Linux x86_64

- C++20 compiler, CMake 3.22+, Ninja, Git, pkg-config;
- Rust/Cargo для сборки TinyASR;
- FFmpeg и FFprobe в `PATH` для developer build;
- development-пакеты SQLite3, ALSA, X11, Xext, Xinerama, Xrandr, Xcursor, Xi, FreeType, Fontconfig и OpenGL.

### Windows 10/11 x64

- Visual Studio 2022 с MSVC x64 и Windows SDK, CMake 3.22+, Git;
- Rust 1.96.0 с target `x86_64-pc-windows-msvc`;
- PowerShell и 7-Zip (`7z` в `PATH`) для зависимостей и упаковки;
- Python не требуется для runtime; Python 3 используется только сборочным загрузчиком для детерминированной генерации `en-ru.tzf` через `tools/subset_tzf.py`.

JUCE 9.0.7 автоматически скачивается CMake в `desktop/build/<тип>/_deps/`; Linux и Windows используют разные официальные архивы с зафиксированными SHA-256. На Windows SQLite 3.51.1 также собирается из pinned amalgamation, а MSVC CRT и Rust `+crt-static` выбраны статическими. TinyASR собирается из соседнего submodule `tinyasr/` командой Cargo с флагом `c-api`; Cargo target dir изолирован внутри CMake build tree, а Release static library линкуется в исполняемые файлы. Поскольку upstream игнорирует `Cargo.lock`, воспроизводимая копия хранится в `patches/tinyasr-Cargo.lock` и автоматически копируется перед `cargo build --locked`.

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

`build.sh` выполняет стандартные команды, которые можно использовать и напрямую:

```bash
cmake -S . -B build/Release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/Release --parallel
```

Первый запуск сборки требует сети для загрузки JUCE. Повторная сборка использует уже распакованные исходники. Существующий Python CLI в корне проекта не требуется для desktop-приложения и его smoke-теста.

Windows PowerShell:

```powershell
rustup default 1.96.0
rustup target add x86_64-pc-windows-msvc
./desktop/build_windows.ps1 -BuildType Release
./desktop/test_windows.ps1 -BuildType Release
```

Используются generator `Visual Studio 17 2022`, архитектура x64 и `desktop/build/Windows/`. Поддерживается только `Release`: Rust staticlib и C++/JUCE используют один release static CRT; Windows Debug с `/MTd`/`_DEBUG` не заявляется. [CI run 52725788599](https://github.com/aisho-alex/TinyASR-Desktop/actions/runs/52725788599) подтвердил Windows build и полный CTest; ручной GUI/WASAPI checklist остаётся отдельной проверкой.

## C++-интеграция ASR

Код находится в `src/asr/`:

- `AsrModel` — проверка TinyASR API 10, загрузка `en-ru.tzf`, Silero VAD и tinypar, настройка CPU-потоков и получение языков из модели;
- `FileTranscription` — порционная передача mono float32 PCM 16 кГц, готовые слова, прогресс, контекст и финальный результат;
- `StreamingSession` — RAII-обёртка потоковой сессии и разбор `partial`/`commit`/`replace`/`eou`;
- `LanguageIdentifier` — tinylid с Silero VAD и выбор языка по первым 30 секундам;
- `ResourceResolver` — поиск ресурсов без абсолютных проектных путей;
- `TranscriptionResult` — язык, вероятность auto detection, слова, соединённый текст и formatted JSON.

`ResourceResolver` проверяет `usr/share/tinyasr-desktop/models/` относительно `usr/bin/` AppImage, `models/` рядом с Windows EXE и ищет проектный `models/` в родительских каталогах developer binary. Для явного переопределения можно задать `TINYASR_MODELS_DIR`. Наличие и непустой размер ресурсов проверяются до загрузки; целостность и совместимость моделей проверяет сам TinyASR, ошибки преобразуются в понятные русские сообщения.

По умолчанию используются `beam=4`, до четырёх CPU-потоков и tinypar. Поддерживаются `title`, `description`, `caption` и `contextScore`.

## FFmpeg-декодирование и worker thread

- `audio/MediaTools` ищет `ffmpeg`/`ffprobe` или `ffmpeg.exe`/`ffprobe.exe` рядом с исполняемым файлом либо в `PATH`; доступны переопределения `TINYASR_FFMPEG` и `TINYASR_FFPROBE`.
- `audio/Process` имеет общий высокоуровневый API и отдельные backends: POSIX использует `posix_spawn`, nonblocking pipes и `waitpid`; Windows использует `CreateProcessW`, `CREATE_NO_WINDOW`, отдельные stdout/stderr pipes и ограниченные очереди поверх reader threads. Shell не вызывается. Отмена, таймауты, закрытие handles/FD и код завершения обрабатываются на обеих платформах.
- `audio/AudioDecoder` передаёт первую аудиодорожку как mono float32 16 кГц порциями примерно до 64 КиБ. FFprobe используется для длительности, при его отсутствии или неизвестной длительности распознавание продолжается.
- `FileTranscriptionRunner` выполняет auto detection по отдельному проходу не более 30 секунд, затем основной проход, отправляет готовые слова и монотонный файловый прогресс.
- `TranscriptionWorker` запускает конвейер вне UI thread. Все его callbacks вызываются в worker thread; UI должен пересылать события в `MessageManager` и проверять время жизни компонента.
- Отмена проверяется между PCM-порциями и каждые 100 мс во время ожидания process pipes. Есть 30-секундный таймаут отсутствия PCM и 10-секундный таймаут FFprobe. Повреждённые файлы, отсутствие аудио, пустой PCM и цифровая тишина возвращают ошибки.

## Раздел «Файл» и UI-потоки

- Выбор через native dialog и drag-and-drop, отображение имени, размера, пути и длительности. Длительность выбранного файла запрашивается в отдельном коротком metadata thread, а не в message thread.
- Языковой список строится из `AsrModel::getLanguages()` и содержит Auto, русский и английский для встроенной модели.
- Start/Cancel, индикатор процента, обработанное время, состояние и промежуточные готовые слова. Повторный запуск и смена файла доступны после завершения или отмены.
- `FilePage` пересылает callbacks worker thread через `MessageManager::callAsync` и проверяет `Component::SafePointer`; компоненты JUCE не изменяются из worker thread.
- `ResultView` переиспользуется файлом, микрофоном и историей. Ошибки показываются внутри раздела и в исчезающем уведомлении без модальных окон.
- Успешный результат автоматически передаётся в `HistoryPage`; отменённые и failed-задачи туда не попадают. Ошибка SQLite показывается отдельно и не отменяет готовую транскрибацию.

## Просмотр результата, таймкоды и экспорт

- Текст соединяется по правилам TinyASR `join`, `\\n` и `\\n\\n`, доступен для выделения, копирования кнопкой и через контекстное меню/клавиши `TextEditor`.
- Переключаемые панели содержат читаемый текст, таблицу «Текст / Начало / Конец» и formatted JSON. Таблица и JSON создаются только при открытии панели или экспорте, без сериализации при каждой промежуточной порции.
- Время форматируется как `MM:SS.mmm`, при часах — `HH:MM:SS.mmm`; переносы в таблице показываются как `\\n` и `\\n\\n`.
- TXT и JSON сохраняются через asynchronous native save dialog. TXT совпадает с отображаемым текстом, JSON создаётся из того же `TranscriptionResult` и сохраняет double-таймкоды и необязательный `join`.
- Язык, вероятность auto detection, источник и длительность видны над результатом. Статус копирования/сохранения и ошибки записи показываются без модальных окон.

## Микрофон и streaming thread

- `MicrophoneTranscriber` получает список входов активного JUCE backend, фильтрует устройства без входных каналов и открывает явную маску из одного/двух входов без воспроизведения. Runtime permission запрашивается перед Start там, где это требуется ОС.
- Audio callback только очищает ненужные output-буферы, смешивает входные каналы в mono, ресемплирует через `LagrangeInterpolator` в 16 кГц, считает RMS/peak и пишет в заранее выделенный lock-free FIFO на 60 секунд. Тяжёлых allocations и вызовов TinyASR в callback нет.
- Streaming thread читает блоки по 20 мс и вызывает `tinyasr_session_push`/`finish`. При auto tinylid запускается после первых секунд речи и повторяет попытку на скользящем фрагменте до 30 секунд; накопленный PCM затем передаётся в сессию без потери начала записи.
- `StreamingResultAccumulator` добавляет `commit`, целиком заменяет результат по tinypar `replace`, хранит `partial` отдельно и учитывает `eou`. Это исключает дублирование финального текста.
- `MicrophonePage` показывает Start/Stop, таймер, RMS/peak, отдельную текущую фразу и зафиксированный текст. Успешный Stop сохраняет результат в историю; ошибки устройства и пустая запись — нет.
- `TinyASRStreamingSmoke` проверяет streaming без аудиоустройства:

```bash
./build/Release/TinyASRStreamingSmoke /путь/к/audio.wav --language auto --events
```

Проверены русская и английская речь, auto detection, partial/EOU и Stop. На длинном тесте получены 11 commit и один tinypar replace; итог содержит ровно 11 повторов исходной фразы без дублирования. Полный UI-захват дополнительно проверен подачей WAV в PipeWire input stream приложения.

## История SQLite

- По умолчанию база находится в `~/.local/share/TinyASR/history.sqlite3`; `TINYASR_HISTORY_FILE` позволяет задать другой путь для разработки и тестов. Каталог создаётся автоматически, используется WAL.
- Миграция схемы версии 1 выполняется транзакционно через `PRAGMA user_version`. Добавление и очистка также транзакционны; statements и connection освобождаются через RAII.
- Записываются ID, дата, источник, имя/путь, язык, вероятность, длительность, параметры, текст и полный JSON. Аудиофайлы и PCM в историю не копируются.
- Поиск по тексту/имени и фильтры источника, языка и периода выполняются параметризованными SQL-запросами. Есть удаление выбранной записи и полная очистка с asynchronous confirmation dialog.
- Повреждённая или недоступная БД приводит к предупреждению в «Истории», но не мешает распознаванию. Уведомление файла/микрофона в этом случае явно сообщает, что результат не сохранён.
- Формат БД, резервное копирование и удаление описаны ниже в разделе «Данные пользователя».
- Проверка backend без Python и модели ASR:

```bash
./build/Release/TinyASRHistorySmoke /tmp/opencode/history-test.sqlite3
```

Проверены перезапуск с сохранением записей, поиск, фильтры, удаление, очистка, микрофонный источник и повреждённая БД.

## Данные пользователя

### История

Файл `~/.local/share/TinyASR/history.sqlite3` на Linux и `%LOCALAPPDATA%\TinyASR\history.sqlite3` на Windows — обычная SQLite 3 база в WAL-режиме, схема `PRAGMA user_version=1`. Таблица `transcriptions` содержит:

| Поле | Содержимое |
|---|---|
| `id`, `created_at_ms` | AUTOINCREMENT ID и Unix-время в миллисекундах |
| `source`, `name`, `path` | `file`/`microphone`, отображаемое имя и исходный путь без копии аудио |
| `language`, `language_probability`, `duration_seconds` | язык, optional auto probability и длительность |
| `parameters_json` | фактические `beam`, `threads`, `paragraphs`, `context_score`, `title`, `description`, `caption` на момент задачи |
| `text` | читаемый текст для поиска и списка |
| `result_json` | JSON с `language`, `language_probability`, `text` и массивом `words`; каждое слово содержит `text`, `start`, `end` и optional `join` |

Для согласованной резервной копии сначала полностью закройте приложение, затем скопируйте БД. Можно использовать SQLite online backup даже при наличии WAL:

```bash
mkdir -p "$HOME/backup"
sqlite3 ~/.local/share/TinyASR/history.sqlite3 \
  ".backup '$HOME/backup/tinyasr-history.sqlite3'"
cp ~/.config/TinyASR/settings.properties "$HOME/backup/tinyasr-settings.properties"
```

Если `sqlite3` CLI не установлен, при закрытом приложении достаточно скопировать `history.sqlite3` и существующие `history.sqlite3-wal`/`history.sqlite3-shm`. Восстановление выполняется обратным копированием при закрытом приложении.

Для полного удаления истории и настроек после выхода из приложения:

```bash
rm -f ~/.local/share/TinyASR/history.sqlite3{,-wal,-shm}
rm -f ~/.config/TinyASR/settings.properties
```

Эти команды не удаляют исходные аудиофайлы и экспортированные TXT/JSON. Переменные `TINYASR_HISTORY_FILE` и `TINYASR_SETTINGS_FILE` позволяют использовать другие пути для тестов или переносимого профиля.

### Настройки

`~/.config/TinyASR/settings.properties` на Linux и `%APPDATA%\TinyASR\settings.properties` на Windows — XML JUCE `PropertiesFile`, текстовый UTF-8 файл с элементами `<VALUE name="…" val="…"/>`. ASR-ключи: `asr.beam`, `asr.threads`, `asr.paragraphs`, `context.score`, `context.title`, `context.description`, `context.caption`. UI-ключи: `window.width`, `window.height`, `ui.tab`, `file.language`, `microphone.language`, `microphone.device`, `history.source`, `history.language`, `history.period`, `result.viewMode`. Некорректные значения заменяются безопасными defaults при чтении; ручное редактирование следует выполнять при закрытом приложении.

## Настройки, тема и горячие клавиши

- `SettingsStore` использует JUCE `PropertiesFile` в ОС-специфичном каталоге (`~/.config/TinyASR/` или `%APPDATA%\TinyASR\`); `TINYASR_SETTINGS_FILE` задаёт отдельный файл для тестов. XML восстанавливается с безопасными диапазонами: `beam=1..32`, `threads=1..64`, `contextScore=0..10`, по умолчанию `beam=4`, до четырёх потоков и tinypar.
- Вкладка «Настройки» содержит beam, потоки, tinypar, title/description/caption и context score. Применение пересоздаёт модель и рабочие страницы только в idle; SQLite-история не затрагивается. Во время активной задачи сохранение блокируется с объяснением.
- Сохраняются размер окна и вкладка, язык файла/микрофона, входное устройство, фильтры истории и активная панель `ResultView`.
- `Desktop::DarkModeSettingListener` применяет системную светлую/тёмную `LookAndFeel_V4` и обновляет её при смене настройки ОС. Обе темы проверены снимками.
- Локальные сочетания работают только в активном приложении: `Ctrl+O` — файл, `Ctrl+R` — Start/Stop, `Ctrl+F` — поиск, `Ctrl+C` — результат, `Esc` — отмена файловой задачи с подтверждением. Listener регистрируется рекурсивно по компонентам, поэтому сочетания работают и из полей ввода; редакторский `Ctrl+C` сохраняет стандартное поведение.
- `TinyASRSettingsSmoke` проверяет clamping, NaN и повреждённый XML.

## AppImage

Повторяемая упаковка выполняется командой:

```bash
./package_appimage.sh Release
```

Скрипт собирает Release, формирует `build/AppDir` и создаёт:

- `../dist/TinyASRDesktop-x86_64.AppImage` — автономный образ для Linux x86_64;
- `../dist/SHA256SUMS.txt` — контрольная сумма;
- `../dist/build-info.txt` — desktop revision/state, build platform, compiler/CMake/Rust, версии JUCE, TinyASR, FFmpeg, appimagetool и SHA-256 каждой модели.

В AppDir входят `TinyASRDesktop`, FFmpeg/FFprobe, четыре несжатые модели, необходимые shared libraries, X11/GTK, ALSA/SPA plugins, значок, `.desktop`, AppStream metadata и лицензии. Python, `.venv`, исходные `.gz` и абсолютные пути к проекту не включаются. `AppRun` задаёт относительные `LD_LIBRARY_PATH`, `ALSA_PLUGIN_DIR`, `SPA_PLUGIN_DIR` и пути к встроенным FFmpeg.

`usr/share/licenses/` содержит лицензии приложения/TinyASR/JUCE/FFmpeg, copyright каждого bundled system package, `bundled-packages.txt` и `SOURCES.md`. Resolver учитывает usrmerge `/lib` ↔ `/usr/lib`, alternatives и ALSA/SPA plugins; если copyright какого-либо bundled-файла не найден, упаковка завершается ошибкой, а не создаёт неполную поставку.

Для packaging дополнительно нужны `curl`, `dpkg-query`, `ldd`, ImageMagick `convert` и `appimagetool`; последний скачивается в `build/tools/` с проверкой зафиксированного SHA-256.

Проверка выполнялась из `/tmp/opencode` при временно скрытом проектном `models/`: AppImage запустился, распознал русский WAV, сохранил файловую и микрофонную записи в SQLite. PipeWire-захват также работает. Открыть файл без dialog можно штатно:

```bash
../dist/TinyASRDesktop-x86_64.AppImage --open /путь/к/audio.wav
```

## Windows ZIP

Предусмотрен только ZIP, без установщика. Зависимости и их неизменяемые URL/SHA-256 находятся в `packaging/windows/dependencies.lock.json`.

```powershell
./desktop/packaging/windows/download_dependencies.ps1
./desktop/build_windows.ps1 -BuildType Release
./desktop/test_windows.ps1 -BuildType Release
./desktop/package_windows.ps1 -BuildType Release -SkipBuild
./desktop/test_windows_package.ps1 -PackageZip ./dist/TinyASRDesktop-0.1.0-windows-x64.zip
```

В ZIP входят `TinyASRDesktop.exe`, статические `ffmpeg.exe`/`ffprobe.exe`, модели и `licenses/`. Не включаются Python, `.venv`, `.gz`, `.pdb`, test executables и исходники. Формируются `dist/build-info-windows-x64.txt`, `dist/SHA256SUMS-windows-x64.txt` и source ZIP с содержимым submodule. Пакет не подписывается Authenticode; это записывается в build info и release notes.

`.github/workflows/windows.yml` выполняет build, CTest, speech integration, ZIP package smoke и source packaging на `windows-2022`. Для тега `v<версия>` после успешных проверок автоматически создаётся GitHub Release:

```bash
git tag v0.1.0
git push origin v0.1.0
```

Тег должен совпадать с версией `project(... VERSION ...)` в `desktop/CMakeLists.txt`. [Release v0.1.0](https://github.com/aisho-alex/TinyASR-Desktop/releases/tag/v0.1.0) опубликован автоматически после успешного [CI run 52742781961](https://github.com/aisho-alex/TinyASR-Desktop/actions/runs/52742781961); ручной GUI checklist остаётся открытым.

## Автоматическое тестирование

```bash
./build.sh Release
./test.sh Release
```

CTest включает unit-тесты текста/JSON/таймкодов/streaming/resources, SQLite и настроек, FFmpeg integration и speech/streaming/lifecycle integration. Небольшие RU/EN fixtures находятся в `desktop/tests/fixtures/` и подключаются по умолчанию; их источники и SHA-256 описаны в соседнем README. При необходимости пути и ожидаемые подстроки можно переопределить:

```bash
./build.sh Release \
  -DTINYASR_TEST_RUSSIAN=/path/to/russian.wav \
  -DTINYASR_TEST_ENGLISH=/path/to/english.wav
./test.sh Release
```

Он проверяет auto/manual, WAV/MP3/MP4, streaming, ошибки, отмену, повторные запуски и быстрое завершение worker. Ожидаемые подстроки настраиваются через `TINYASR_TEST_RUSSIAN_TEXT` и `TINYASR_TEST_ENGLISH_TEXT`. Команды ASan/UBSan/TSan, offline-проверка и выполненный ручной UI checklist описаны в [`TESTING.md`](TESTING.md).

## Smoke-тест без Python

Собирается консольный target `TinyASRAsrSmoke`. Он запускает тот же `TranscriptionWorker`, декодирует аудио/видео через FFmpeg и выводит JSON в stdout:

```bash
./build/Release/TinyASRAsrSmoke /путь/к/russian.wav \
    --language auto --beam 4 --threads 4
```

Поддерживаются форматы FFmpeg, включая WAV, MP3, M4A, OGG, FLAC и видео с аудиодорожкой. Необязательный `--progress` печатает стадию, процент и обработанное время в stderr. Проверка отмены:

```bash
./build/Release/TinyASRAsrSmoke long.mp3 --language ru --cancel-after 0.2
# Ожидаемый код выхода: 130
```

Дополнительные параметры `--models-dir`, `--ffmpeg`, `--ffprobe`, `--no-paragraphs`, `--title`, `--description`, `--caption` и `--context-score` перечислены в `--help`.

Для сравнения с существующим CLI при тех же параметрах:

```bash
../.venv/bin/python ../transcribe.py /tmp/russian.wav \
    --language ru --beam 4 --threads 4 --json -o /tmp/cli.json
./build/Release/TinyASRAsrSmoke /tmp/russian.wav \
    --language ru --beam 4 --threads 4 > /tmp/cpp.json
```

Проверки на русском Common Voice sample подтвердили совпадение текста и таймкодов WAV с CLI; auto-режим выбрал русский язык. На этапе 3 дополнительно проверены MP3, M4A, OGG и MP4, отмена ручного/auto-режима, остановившийся FFmpeg, повреждённые данные, видео без аудио и тишина. `ldd` не показывает зависимостей от `libtinyasr.so` или Python, поскольку ASR линкуется статически.

## Воспроизводимая сборка и финальная поставка

Из корня исходного пакета:

```bash
git submodule update --init tinyasr
./desktop/build.sh Release
./desktop/test.sh Release
./desktop/package_appimage.sh Release
(cd dist && sha256sum -c SHA256SUMS.txt)
.venv/bin/python transcribe.py --help >/dev/null
```

Для полного speech integration перед build передаются `TINYASR_TEST_RUSSIAN`/`TINYASR_TEST_ENGLISH`, как показано выше. Проверка shared libraries:

```bash
LD_LIBRARY_PATH="desktop/build/AppDir/usr/lib" \
  ldd desktop/build/AppDir/usr/bin/TinyASRDesktop | grep 'not found' && exit 1
LD_LIBRARY_PATH="desktop/build/AppDir/usr/lib" \
  ldd desktop/build/AppDir/usr/bin/ffmpeg | grep 'not found' && exit 1
```

Процедура повторяема на одном build host, но не заявляется как bit-for-bit reproducible на разных ОС: FFmpeg и shared libraries берутся из системных Ubuntu-пакетов, а AppImageKit/mksquashfs может сохранять метаданные сборки. Точные версии и hashes фиксируются в `dist/build-info.txt`; JUCE и appimagetool скачиваются только при совпадении зафиксированных SHA-256.

Все generated/cache-каталоги отделены от исходников и моделей: `desktop/build/`, `dist/`, `.cache/`, `.venv/`, `models/`, `tinyasr/target/` и Python bytecode перечислены в `.gitignore` (Rust target также игнорируется submodule). В Git не входят AppImage, `.so`, `.a`, `.o`, `.venv`, build trees или test databases. Developer `models/` используется только сборкой/упаковкой; runtime AppImage читает собственный `usr/share/tinyasr-desktop/models/`.

Финальный smoke-test включает Release/ASan/UBSan/TSan tests, запуск AppImage вне проекта при скрытом developer `models/`, файловую и микрофонную записи в SQLite, отсутствие missing libraries и `.gz`/`.venv`, проверку SHA-256 и запуск старого Python CLI. Результаты и UI checklist зафиксированы в [`TESTING.md`](TESTING.md).

## Лицензии

Основной текст — [`NOTICE.md`](../NOTICE.md). Проект использует AGPL-3.0-or-later; TinyASR и его модели — GPL-3.0-or-later с exception, JUCE — AGPLv3 либо коммерческую лицензию, Silero VAD — MIT, SQLite — public domain. FFmpeg в текущей Ubuntu-сборке содержит GPL-компоненты; лицензии ALSA/PipeWire/GTK/X11 и остальных библиотек сохраняются отдельно. Все package copyrights и `SOURCES.md` входят в AppImage. Если условия AGPLv3 не подходят для конкретного распространения, требуется отдельная проверка лицензий и может потребоваться коммерческая лицензия JUCE.
