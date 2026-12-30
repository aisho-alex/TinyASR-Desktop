# План добавления Windows-сборки TinyASR Desktop

Дата составления: 30.12.2026
Статус: **v0.1.0 с en-ru опубликован и проверен; ручной GUI/WASAPI checklist остаётся открытым**
Основа: аудит текущих `desktop/CMakeLists.txt`, исходников `desktop/src/`, тестов и сценариев AppImage.

## Прогресс реализации

- [x] Зафиксированы JUCE 9.0.7 Windows, SQLite 3.51.1, FFmpeg `2026-12-24-git-2e805fa820`, Rust 1.96.0 и модели на pinned revision; создан lock manifest.
- [x] Загрузчик зависимостей реализован и реально проверен: архивы распакованы, SHA-256 EXE/моделей/лицензий совпали.
- [x] CMake адаптирован для MSVC, `tinyasr.lib`, Windows system libraries, static CRT, pinned SQLite, `/utf-8`, icon/version metadata; Linux configuration сохранена.
- [x] Реализованы общий Process API, POSIX и Win32 backends, поиск `.exe`, sibling `models/`, `%APPDATA%` и `%LOCALAPPDATA%`.
- [x] Адаптированы Windows test helpers и `IntegrationTests.ps1`; добавлены воспроизводимые RU/EN fixtures.
- [x] Linux Release и Debug builds и полный CTest прошли **5/5**; clean Release, ASan/UBSan и TSan также прошли **5/5**. AppImage пересобран, SHA-256 и Python CLI smoke прошли (30.12.2026).
- [x] Реализованы PowerShell build/test/package/source/package-smoke scripts; все прошли PowerShell parser check. ZIP packaging дополнительно прошёл dry-run на фиктивном ignored EXE: staging, models, licenses, ZIP и SHA-256 сформированы, тестовые артефакты удалены.
- [x] Source ZIP script проверен: archive содержит основной проект и содержимое TinyASR submodule.
- [x] Добавлен `.github/workflows/windows.yml` с build/test/package и автоматическим unsigned Release по `v*`; YAML parsing и `actionlint` прошли.
- [x] Обновлены README, TESTING, NOTICE и Windows SOURCES/licenses.
- [x] Независимый read-only audit выявил 10 конкретных проблем; все исправлены и повторно проверены. Последний Debug CRT blocker закрыт явным ограничением Windows `Release`.
- [x] Фактически собраны MSVC/Rust targets и пройден полный CTest на `windows-2022`: [run 52725788599](https://github.com/aisho-alex/TinyASR-Desktop/actions/runs/52725788599), commit `1483320`.
- [x] На том же run собран Windows ZIP, пройден package smoke из пути с кириллицей/пробелами, source packaging и artifact upload; все обязательные steps успешны.
- [x] Compact artifacts подтверждены [run 52728857058](https://github.com/aisho-alex/TinyASR-Desktop/actions/runs/52728857058): все обязательные steps успешны, artifact — **133 937 719 байт (~128 МиБ)** вместо ~1,39 ГБ; source ZIP локально — 2,3 МБ.
- [ ] Выполнить ручной Windows checklist: GUI, WASAPI/микрофон, темы, DPI, native dialogs, offline.
- [x] Публичный [Release v0.1.0](https://github.com/aisho-alex/TinyASR-Desktop/releases/tag/v0.1.0) создан автоматически: [run 52742781961](https://github.com/aisho-alex/TinyASR-Desktop/actions/runs/52742781961), обе jobs успешны. Windows ZIP скачан из Release, SHA-256 `312c6823…fc5` совпал с checksum file; внутри только `en-ru.tzf` с ожидаемым hash, `en-ru-uk` отсутствует.
- [x] Реализован настоящий `en-ru`-only пакет для обеих ОС: `tools/subset_tzf.py` удаляет украинскую языковую строку, token block, output/embedding rows и pieces из pinned `en-ru-uk`; итоговый `en-ru.tzf` имеет SHA-256 `7657cf4b…9648`, поддерживает только `en,ru`, отклоняет `uk` и проходит RU/EN auto smoke.
- [x] En-ru dependency generation, полный Windows CTest и ZIP package smoke подтверждены [run 52738345347](https://github.com/aisho-alex/TinyASR-Desktop/actions/runs/52738345347); artifact — **132 978 029 байт (~127 МиБ)**. Linux CTest **5/5**, Python CLI и AppImage packaging также прошли с `en-ru.tzf`.

## 1. Цель и результат

Добавить воспроизводимую сборку нативного Windows-приложения TinyASR Desktop с теми же основными возможностями, что у Linux-версии:

- файловая транскрибация WAV/MP3/M4A/OGG/FLAC и видео через встроенные FFmpeg/FFprobe;
- микрофонная streaming-транскрибация через Windows audio backend JUCE/WASAPI;
- автоматическое определение языка, tinypar, история SQLite, настройки, темы, горячие клавиши и экспорт;
- автономная работа после распаковки ZIP без Python, `.venv`, исходников проекта, developer-каталога `models/` и сетевого доступа;
- сборка, тестирование, упаковка и публикация артефактов в GitHub Actions.

Целевые артефакты для Windows x64:

1. `TinyASRDesktop-<version>-windows-x64.zip` — автономный комплект без установщика; профиль пользователя хранится в системных каталогах, а не рядом с EXE.
2. `SHA256SUMS-windows-x64.txt` и `build-info-windows-x64.txt`.
3. `TinyASRDesktop-<version>-source.zip` — исходники проекта с содержимым submodule.
4. Комплект лицензий, сведения об исходниках и манифест версий/хешей зависимостей.

Сгенерированные бинарники не коммитятся в `dist/`: они публикуются как GitHub Actions artifacts и GitHub Release assets.

## 2. Базовые допущения

Эти решения позволяют начать работу без блокирующих вопросов. Их следует подтвердить на этапе 0.

| Вопрос | Базовое решение |
|---|---|
| ОС и архитектура | Windows 10/11 x64; ARM64 и 32-bit не входят в первый этап |
| Toolchain | MSVC 2022, CMake, Rust `x86_64-pc-windows-msvc`; нативная сборка на Windows runner, не cross-compile с Linux |
| Runner | Явно закреплённый `windows-2022`, а не перемещаемый `windows-latest` |
| Поставка | Только ZIP, без установщика |
| Модели | Настоящий `en-ru` для Windows и Linux, детерминированно генерируемый `tools/subset_tzf.py` из pinned upstream `en-ru-uk`; итоговый SHA-256 зафиксирован |
| FFmpeg | FFmpeg и FFprobe входят в комплект; выбран gyan.dev static essentials `2026-12-24-git-2e805fa820`, GPLv3 |
| Релизы | Сборка на PR/main ветках и `workflow_dispatch`; публикация Release автоматически по версионному тегу |
| Подпись | Authenticode не используется; unsigned статус указывается в build info и release notes |

Вне первого этапа: Microsoft Store/MSIX, автоматическое обновление, Windows on ARM, установка ассоциаций файлов, системные глобальные горячие клавиши и перенос Python CLI на Windows.

## 3. Текущее состояние и основные пробелы

| Область | Что есть сейчас | Что требуется для Windows |
|---|---|---|
| UI и ASR | C++20/JUCE 9.0.7, статическая TinyASR, кроссплатформенная большая часть логики | Проверить компиляцию MSVC и FFI; исправить платформенные предположения |
| CMake | Linux archive JUCE, `libtinyasr.a`, `m`, `${CMAKE_DL_LIBS}`, системный SQLite | Выбрать Windows archive JUCE, `tinyasr.lib`, Windows system libraries и воспроизводимый SQLite |
| FFmpeg process | `posix_spawn`, `fork`-style FD, `pipe`, `poll`, `read`, `waitpid`, `kill` | Отдельная Win32-реализация без появления консольного окна и с сохранением отмены/таймаутов |
| Поиск FFmpeg | Unix `PATH` с `:`, `access(X_OK)`, имена `ffmpeg`/`ffprobe` | `.exe`, `;`, Windows path semantics, bundled tools рядом с приложением |
| Ресурсы | AppImage `usr/share/tinyasr-desktop/models` и поиск developer `models/` | Явный Windows layout рядом с EXE, сохранение developer и override-режимов |
| Пользовательские данные | Жёстко `~/.config/TinyASR` и `~/.local/share/TinyASR` | `%APPDATA%` для настроек и `%LOCALAPPDATA%` для истории |
| Тесты | Bash integration script, `setenv`, shell fake FFmpeg | Кроссплатформенные helpers и Windows integration driver |
| Упаковка | `package_appimage.sh`, Linux shared-library resolver | Отдельный Windows staging/ZIP, `.ico`, version metadata, лицензии |
| CI | `.github/workflows/` отсутствует | Windows workflow с submodule, зависимостями, тестами, artifacts и Release |

Важно: простого добавления YAML-файла недостаточно — текущий `desktop/src/audio/Process.*` и часть `AudioDecoder.cpp` физически не скомпилируются под Windows.

## 4. Этап 0 — технический spike и фиксация решений

### Задачи

- На чистой Windows 11 VM или временном `windows-2022` runner проверить:
  - `cargo build --locked --release --features c-api --target x86_64-pc-windows-msvc`;
  - имя и состав получаемой Rust static library;
  - линковку минимального C++ smoke-target с TinyASR C API через MSVC;
  - список native system libraries, который Rust сообщает для staticlib;
  - запуск минимального FFI smoke: загрузку модели и обработку заранее подготовленного mono float32 PCM 16 кГц без FFmpeg и POSIX-dependent desktop targets.
- Проверить два согласованных варианта CRT:
  1. предпочтительный для автономной per-user поставки: MSVC static runtime и Rust `+crt-static`;
  2. запасной: MSVC dynamic runtime и Rust default CRT с официальным VC++ redistributable рядом с приложением или иной проверенной схемой runtime.
- Выбрать конкретную Windows-сборку FFmpeg/FFprobe. Предпочтение — статические EXE из неизменяемого архива конкретной версии, без набора рядом лежащих DLL. Зафиксировать происхождение, build configuration, лицензию, SHA-256 и способ получения соответствующих исходников.
- Проверить, что официальный JUCE 9.0.7 Windows archive доступен; записать его SHA-256. Не подставлять hash от Linux archive.
- Подтвердить допущения из раздела 2. Authenticode исключён по решению пользователя.

### Критерий завершения

Минимальный C++/Rust FFI smoke на Windows загружает модель и обрабатывает подготовленный PCM. CRT и FFmpeg source выбраны, ZIP layout зафиксирован; найденные ограничения вписаны в этот план. Полный `TinyASRAsrSmoke.exe` становится обязательным после переноса process/FFmpeg на этапе 2.

Если TinyASR staticlib не линкуется или даёт некорректный runtime, сначала устранить эту проблему: остальная упаковка зависит от её результата.

## 5. Этап 1 — кроссплатформенная система сборки

### 5.1. CMake и Rust

Обновить `desktop/CMakeLists.txt`:

- ветвить только платформенные значения через `if(WIN32)` / `if(UNIX AND NOT APPLE)`, не дублируя весь файл;
- для Windows использовать официальный JUCE Windows ZIP с отдельным зафиксированным SHA-256;
- задавать имя imported library по платформе: `libtinyasr.a` или `tinyasr.lib`;
- использовать явный Cargo target и изолированный target dir внутри build tree, чтобы Debug/Release и разные платформы не смешивались;
- добавить `--locked`, корректные `DEPENDS`/`BYPRODUCTS`, `IMPORTED_LOCATION_RELEASE` и зависимость `tinyasr_native`;
- подключить требуемые Windows system libraries по фактическому выводу Rust/линкера, не копируя Linux `m` и `dl` в Windows-ветку;
- согласовать MSVC runtime C++ и Rust по результатам spike;
- сохранить существующую Linux single-config Ninja-сборку и добавить поддержку multi-config Visual Studio generator.

Предлагаемые Windows-команды для локальной разработки:

```powershell
cmake -S desktop -B desktop/build/Windows `
  -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON
cmake --build desktop/build/Windows --config Release --parallel
ctest --test-dir desktop/build/Windows -C Release --output-on-failure
```

Это ориентир интерфейса, а не ожидание, что команды заработают до переноса runtime.

### 5.2. SQLite

Убрать зависимость Windows-сборки от случайно установленной системной SQLite:

- добавить pinned SQLite amalgamation через `FetchContent` либо небольшой vendored third-party пакет с URL, версией и SHA-256;
- создать единый CMake target, который на обеих ОС предоставляет `SQLite::SQLite3`;
- включить только необходимые опции, не менять схему и WAL-поведение истории;
- записывать SQLite version/hash в build metadata.

Предпочтителен pinned CMake dependency, а не неявный `vcpkg` на developer machine. Если выбирается `vcpkg`, обязательно добавить manifest и lock baseline.

### 5.3. Локальные сценарии

Добавить Windows-эквиваленты, не изменяя существующие Bash-сценарии:

- `desktop/build_windows.ps1`;
- `desktop/test_windows.ps1`;
- позднее `desktop/package_windows.ps1`.

Сценарии должны проверять наличие инструментов, возвращать ненулевой код при ошибке и корректно работать при пробелах в пути checkout. Linux принимает `Release|Debug`; Windows на первом этапе явно ограничен `Release`, поскольку Rust staticlib и C++/JUCE используют release static CRT.

### Критерий завершения

На Windows CMake configure и минимальный JUCE/SQLite/Rust FFI target проходят успешно; на Linux по-прежнему проходят `./desktop/build.sh Release` и `./desktop/test.sh Release`. Сборка всех Windows application/test targets и полный CTest-набор являются критерием этапа 2 после переноса process API.

## 6. Этап 2 — перенос Windows runtime

### 6.1. Абстракция процесса FFmpeg

Провести ограниченный рефакторинг `desktop/src/audio/Process.*`:

- убрать из публичного интерфейса `pid_t` и Unix file descriptors;
- оставить высокоуровневые операции запуска, чтения stdout/stderr, проверки завершения, получения exit code и гарантированной остановки;
- вынести POSIX-реализацию в `ProcessPosix.cpp`, Windows — в `ProcessWindows.cpp`; общие RAII-типы не должны допускать утечек handle/FD;
- не запускать FFmpeg через `cmd.exe` или shell.

Windows backend реализовать на Win32 API:

- `CreateProcessW` с корректным построением и quoting UTF-16 command line;
- `CREATE_NO_WINDOW`, stdin из `NUL`, отдельные stdout/stderr pipes;
- наследуются только необходимые child-side handles;
- чтение stdout и stderr без взаимной блокировки — через overlapped I/O/events либо два аккуратно завершаемых reader thread;
- ожидание process/IO с теми же интервалами отмены, 30-секундным PCM timeout и 10-секундным FFprobe timeout;
- `GetExitCodeProcess`, идемпотентное завершение и `TerminateProcess` как последняя мера;
- закрытие всех handles при успехе, ошибке запуска, отмене и разрушении объекта.

`AudioDecoder.cpp` после этого должен использовать общий интерфейс, а не содержать второй самостоятельный Windows pipeline. Поведение ошибок и `OperationCancelled` сохранить.

### 6.2. Поиск инструментов и Unicode-пути

В `MediaTools`/`AudioDecoder`:

- искать `ffmpeg.exe` и `ffprobe.exe` рядом с `TinyASRDesktop.exe`;
- сохранить `TINYASR_FFMPEG` и `TINYASR_FFPROBE`;
- для developer/PATH-поиска использовать `;` и Windows executable semantics; Unix-ветку не менять;
- не применять `access(X_OK)` на Windows;
- проверить аргументы и входные файлы с пробелами, кириллицей и не-ASCII символами;
- не использовать узкие ANSI Windows API. Для файловых тестов предпочесть JUCE file streams либо явный Unicode-aware API вместо потенциально locale-dependent `std::ifstream(UTF-8 path)`.

### 6.3. Расположение моделей

Задать стабильный Windows layout:

```text
TinyASR Desktop/
  TinyASRDesktop.exe
  ffmpeg.exe
  ffprobe.exe
  models/
    en-ru.tzf
    silero_vad.onnx
    tinypar.tpar
    tinylid.bin
  licenses/
```

В `ResourceResolver`:

- добавить sibling `models/` как первый стандартный Windows bundled path;
- сохранить `TINYASR_MODELS_DIR`, текущий AppImage path и developer search;
- сделать сообщение об отсутствии ресурсов нейтральным к ОС, а не упоминающим только AppImage;
- добавить unit tests приоритетов bundled/override/developer и пустых файлов.

### 6.4. Настройки и история

В `SettingsStore` и `HistoryStore` использовать ОС-специфичные default paths:

- Windows settings: `%APPDATA%\TinyASR\settings.properties`;
- Windows history: `%LOCALAPPDATA%\TinyASR\history.sqlite3`;
- Linux paths оставить без изменений;
- `TINYASR_SETTINGS_FILE` и `TINYASR_HISTORY_FILE` сохранить на всех ОС.

Не мигрировать автоматически несуществующие Linux-файлы на Windows. Каталоги создавать лениво и показывать понятную ошибку при недоступности, не теряя готовый результат транскрибации.

### 6.5. UI и микрофон

Проверить без переписывания общей UI-логики:

- WASAPI input, default device, 1/2 канала, sample-rate conversion и устройства без входных каналов;
- Windows microphone privacy setting и понятное сообщение при запрете доступа;
- native open/save dialogs, drag-and-drop, `--open`, second instance behavior;
- native title bar, DPI 100/150/200%, light/dark mode, русские строки и TXT/JSON export;
- `Ctrl+O/R/F/C`, `Esc`, закрытие окна во время активной задачи.

Дефекты общей логики исправлять кроссплатформенно; Windows-only workaround изолировать и покрывать тестом, где это возможно.

### Критерий завершения

Developer build вне каталога проекта распознаёт RU/EN файлы, auto detection работает, микрофон записывает результат, отмена и повторный запуск не зависают, настройки и история переживают перезапуск.

## 7. Этап 3 — упаковка Windows

### 7.1. Staging и метаданные

Создать `desktop/packaging/windows/` и `desktop/package_windows.ps1`:

- собрать Release, затем формировать чистый staging-каталог только из явного allowlist;
- скопировать приложение, FFmpeg/FFprobe, четыре несжатые модели и лицензии;
- исключить `.pdb` из обычной поставки либо выкладывать их отдельным diagnostics artifact; исключить `.gz`, `.venv`, test executables, исходники и абсолютные developer paths;
- позволить JUCE сгенерировать Windows `.ico` из существующего `desktop/packaging/icon.svg`; не передавать ICO как входной `ICON_BIG`;
- добавить Windows version resource: product name, file/product version из `project(... VERSION ...)`, copyright и описание;
- проверить PE dependencies (`dumpbin /dependents` или эквивалент) и отсутствие непредусмотренных DLL;
- сформировать ZIP из staging, а не из developer build tree.

### 7.2. Формат ZIP

По решению пользователя установщик не реализуется. ZIP должен:

- содержать один верхнеуровневый каталог `TinyASRDesktop-<version>-windows-x64/`;
- запускаться после распаковки без прав администратора и без записи рядом с EXE;
- хранить настройки и историю в `%APPDATA%`/`%LOCALAPPDATA%`;
- сохранять один и тот же staging между package smoke и публикацией;
- не называться portable-профилем: пользовательские данные всё равно системные;
- явно указывать unsigned Authenticode статус.

ZIP называть просто Windows bundle, не обещать полностью portable-профиль.

### 7.3. Лицензии и соответствующие исходники

Создать Windows-вариант `SOURCES.md` и манифест bundled components:

- приложение/AGPL, TinyASR/GPL+exception, JUCE/AGPL, модели, Silero VAD/MIT, SQLite;
- точная FFmpeg build license и notices именно выбранной Windows-сборки — нельзя копировать только Ubuntu copyright;
- URL/ревизии/SHA-256 всех скачанных binary/source dependencies;
- информация о получении соответствующих исходников TinyASR Desktop, TinyASR submodule, JUCE и FFmpeg;
- для релиза приложить source bundle проекта с содержимым submodule на зафиксированной ревизии либо иной юридически проверенный способ предоставления corresponding source.

До публикации выполнить отдельную проверку GPL/AGPL/FFmpeg redistribution. Простого каталога `licenses/` без сведений об исходниках недостаточно считать автоматически полным compliance.

### 7.4. Build info и контрольные суммы

`build-info-windows-x64.txt` должен содержать:

- Git commit и submodule commit, состояние source tree;
- workflow run ID и ссылку на run при CI-сборке;
- Windows runner, MSVC, CMake, Rust, JUCE, SQLite и FFmpeg;
- CRT choice и target architecture;
- URL/SHA-256 dependency archives;
- SHA-256 каждой модели и каждого bundled EXE/DLL;
- список файлов поставки и итоговый размер.

Сформировать SHA-256 для ZIP. Использовать отдельные Windows-имена metadata, чтобы не перезаписывать Linux `build-info.txt` и `SHA256SUMS.txt`.

### Критерий завершения

ZIP создан из чистого checkout. Поставка запускается вне репозитория при переименованном/отсутствующем developer `models/`, не требует сети и содержит полный набор notices/build metadata.

## 8. Этап 4 — тесты и проверка поставки

### 8.1. Адаптация автоматических тестов

- Заменить Unix-only `setenv`/`unsetenv` в `UnitTests.cpp` на кроссплатформенный test helper.
- Перенести `tests/IntegrationTests.sh` на Windows driver `IntegrationTests.ps1` либо на единый кроссплатформенный test runner. Python допускается только как CI/dev test dependency, но не как runtime приложения; предпочтительный вариант — PowerShell, поскольку текущие desktop-тесты не требуют Python.
- Заменить `fake-ffmpeg.sh` в `MediaSmoke.cpp` Windows-совместимым test helper executable, который пишет в stderr и возвращает код 7. Не вызывать shell из production process API.
- Передавать bundled FFmpeg/FFprobe тестам через resolver/environment так, чтобы CTest не зависел от глобально установленного FFmpeg.
- Использовать только изолированные `TINYASR_*` paths; CI не должен читать реальные профиль и историю пользователя.

### 8.2. Обязательный CI-набор

На каждой Windows CI-сборке:

1. Build all Release targets.
2. `unit.core`, `unit.history`, `unit.settings`.
3. `integration.media`: WAV, PCM chunks, duration limit, FFprobe, corrupt/missing/no-audio/silence, process stderr.
4. Отмена до запуска, после первой PCM-порции и на длинном файле; отсутствие зависших процессов.
5. Speech integration с небольшими лицензионно чистыми RU/EN fixtures: auto/manual, WAV/MP3/MP4, streaming, tinypar и worker lifecycle.
6. Package smoke: распаковать ZIP в каталог с пробелами и кириллицей, запустить console ASR smoke с bundled models/tools и проверить ожидаемый текст.
7. Проверить checksums, allowlist файлов, отсутствие `.gz`/`.venv`/developer paths и наличие лицензий.

Speech fixtures добавить в репозиторий при приемлемом размере либо скачивать по неизменяемым URL с SHA-256 и указанием лицензии. Не делать тест зависимым от ручного локального пути.

Windows hosted runner не заменяет проверку реального микрофона. Streaming from WAV обязателен в CI, физический microphone checklist — перед релизом.

### 8.3. Ручной release checklist

Проверить минимум на чистой Windows 11 x64 VM и, если заявляется поддержка, на Windows 10 x64:

- распаковка ZIP и запуск без администратора, перемещение каталога и повторный запуск;
- ZIP без FFmpeg в системном `PATH`;
- offline file transcription WAV/MP3/MP4, RU/EN/auto, progress/cancel/restart;
- входной и выходной пути с пробелами/Unicode, `--open`, native dialogs и drag-and-drop;
- микрофон WASAPI, разрешение/запрет privacy, смена default input и Stop;
- история, поиск/фильтры/удаление, экспорт TXT/JSON и перезапуск;
- светлая/тёмная тема, DPI scaling, горячие клавиши, закрытие во время задачи;
- отсутствие процессов FFmpeg после отмены/выхода;
- сохранение пользовательских данных после удаления и повторной распаковки ZIP;
- запуск на машине без build tools, Python и Rust.

Обновить `desktop/TESTING.md` отдельным Windows-разделом с фактическими результатами; не переносить туда результаты Linux как будто они проверены на Windows.

### 8.4. Регрессия Linux

После рефакторинга процесса, resolver и paths повторить существующий Linux Release-набор, speech integration и AppImage smoke. ASan/UBSan/TSan запускать по действующему `desktop/TESTING.md`; не заявлять Windows support эквивалентным sanitizer coverage.

## 9. Этап 5 — GitHub Actions

### 9.1. Workflow

Добавить `.github/workflows/windows.yml` с событиями:

```yaml
on:
  pull_request:
  push:
    branches: [main]
    tags: ['v*']
  workflow_dispatch:
```

При необходимости добавить path filters для `desktop/**`, `tinyasr`, `patches/**`, dependency manifests и самого workflow, но не исключить изменения общего `CMakeLists.txt` или лицензий из сборки.

Основные правила:

- `runs-on: windows-2022`, `shell: pwsh` для Windows-команд;
- `actions/checkout` с `submodules: recursive` и проверкой ожидаемого submodule commit;
- минимальные `permissions: contents: read`; `contents: write` только отдельному release job на теге;
- third-party actions фиксировать по полному commit SHA, обновления — через Dependabot;
- таймауты job/step, `concurrency` по ref с отменой повторных PR-сборок, но без отмены tag release;
- никаких секретов в обычной build/test/package job;
- загрузка test logs и build metadata при failure.

### 9.2. Зависимости и кэш

Добавить машиночитаемый lock manifest, например `desktop/packaging/windows/dependencies.lock.json`:

- JUCE Windows archive, FFmpeg/FFprobe archive и модели;
- immutable URL/version или upstream revision;
- SHA-256 архивов и распакованных критичных файлов;
- license/source references.

Модели не коммитить: скачивать четыре `.gz` с Hugging Face на pinned revision, проверять hash, распаковывать и повторно проверять известные SHA-256 несжатых файлов. Для этого достаточно стандартной библиотеки Python на runner либо отдельного небольшого script; устанавливать весь Python runtime приложения не требуется.

Кэшировать Cargo registry/build и dependency archives по hash lockfiles. После восстановления кэша снова проверять SHA-256. При исчезновении upstream-файла кэш не должен молча подменять зависимость другой версией.

Release job не должен зависеть от непроверенного локального developer cache.

### 9.3. Build, test, package

Последовательность job:

1. Checkout с submodule.
2. Verify/pin MSVC, Rust target, CMake и dependency tools; записать versions.
3. Restore/download dependencies и verify hashes.
4. Configure/build Release.
5. CTest и speech integration.
6. Package staging и ZIP.
7. Провести smoke именно упакованного комплекта.
8. Проверить зависимости PE, licenses, checksums и build info.
9. Upload artifact.

На PR и main artifact хранить ограниченный срок, например 14 дней. На tag сохранить неизменяемый Release asset. Не публиковать автоматически артефакты из fork PR.

### 9.4. Release

Отдельный job для `v*`:

- проверить соответствие тега версии проекта;
- скачать только успешно проверенный artifact текущего workflow run;
- приложить ZIP, checksums, build info, source bundle и release notes;
- публикацию выполнять через `gh release` с минимально необходимым token permission либо через pinned action;
- не использовать `--clobber` для уже опубликованного релиза без явной необходимости;
- по желании защитить release job GitHub Environment с manual approval.

### 9.5. Unsigned-поставка и происхождение сборки

По решению пользователя Authenticode не используется. Build info и release notes обязаны явно содержать unsigned-статус и предупреждение о возможном SmartScreen prompt. Workflow не ожидает signing secrets и не имеет скрытого signing step. Для происхождения сборки сохраняются GitHub run URL, commit/submodule revisions, lock manifest, SHA-256 и source archive. При желании позже можно добавить artifact attestation/SBOM, не меняя решения об Authenticode.

## 10. Этап 6 — документация

Обновить:

- корневой `README.md`: Windows download/install/run, поддерживаемые ОС и ссылка на Release;
- `desktop/README.md`: prerequisites, PowerShell build/test/package, Windows paths и layout;
- `desktop/TESTING.md`: автоматические и ручные Windows-проверки, ограничения hosted runner;
- `NOTICE.md`: Windows bundled components и выбранный FFmpeg;
- `desktop/packaging/SOURCES.md` или отдельный Windows `SOURCES.md`: source correspondence;
- release notes: version, requirements, checksums, signing status и известные ограничения.

Документировать фактические команды и результаты только после их проверки. Linux AppImage-инструкции оставить рабочими и отделить от Windows.

## 11. Предлагаемый состав изменений

Новые файлы (точные имена можно уточнить при реализации):

```text
.github/workflows/windows.yml
desktop/build_windows.ps1
desktop/test_windows.ps1
desktop/package_windows.ps1
desktop/package_source.ps1
desktop/test_windows_package.ps1
desktop/src/audio/ProcessPosix.cpp
desktop/src/audio/ProcessWindows.cpp
desktop/packaging/windows/dependencies.lock.json
desktop/packaging/windows/download_dependencies.ps1
desktop/packaging/windows/SOURCES.md
desktop/packaging/windows/licenses/
desktop/tests/IntegrationTests.ps1
desktop/tests/FakeProcess.cpp
desktop/tests/TestUtilities.cpp
desktop/tests/TestUtilities.h
desktop/tests/fixtures/
docs/WINDOWS_BUILD_PLAN.md
```

Изменяемые файлы прежде всего:

```text
desktop/CMakeLists.txt
desktop/src/audio/Process.h
desktop/src/audio/Process.cpp
desktop/src/audio/AudioDecoder.cpp
desktop/src/asr/ResourceResolver.cpp
desktop/src/settings/SettingsStore.cpp
desktop/src/history/HistoryStore.cpp
desktop/tests/UnitTests.cpp
desktop/tests/MediaSmoke.cpp
README.md
desktop/README.md
desktop/TESTING.md
NOTICE.md
```

Не удалять существующие Bash/AppImage-файлы: Linux остаётся поддерживаемой платформой.

## 12. Порядок выполнения и контрольные вехи

| Веха | Содержание | Признак готовности |
|---|---|---|
| M1 | Spike, dependency lock, CMake/MSVC/Rust/SQLite | Минимальный Windows FFI target компонуется и работает, Linux build не сломан |
| M2 | Process/FFmpeg, resources, user paths | Windows developer build проходит unit/media/speech tests |
| M3 | Микрофон/UI, staging, ZIP, licenses | Автономный комплект проходит offline smoke и ручной checklist |
| M4 | GitHub Actions, artifacts, Release | Чистый tag run воспроизводит проверенные артефакты |
| M5 | Финальная unsigned-публикация | ZIP/source/checksums опубликованы, unsigned статус задокументирован |

M2 является главным техническим риском. Не начинать с тонкой настройки ZIP/Release до успешного speech smoke на Windows.

## 13. Итоговые критерии приёмки

Windows-сборка считается готовой, когда одновременно выполнено:

- чистый clone с submodule собирается documented-командами без ручного копирования файлов;
- CI на Windows зелёный, включая unit, media, speech и package smoke;
- ZIP распаковывается и запускается без прав администратора;
- ZIP работает вне checkout, без Python/Rust/FFmpeg в `PATH` и без сети;
- файловая RU/EN/auto и микрофонная транскрибация работают, отмена не оставляет процессов;
- Unicode/пробелы в путях, SQLite history/settings и export проверены;
- все bundled dependencies имеют зафиксированные версии, hashes, notices и source information;
- Release содержит ожидаемые файлы и корректные SHA-256;
- существующие Linux build/tests/AppImage smoke продолжают проходить.

## 14. Риски и способы снижения

| Риск | Последствие | Снижение |
|---|---|---|
| Rust staticlib/MSVC CRT или system-link несовместимость | Приложение не линкуется либо падает | Ранний M1 spike, согласованный CRT, минимальный FFI smoke |
| Блокировка stdout/stderr или handles в Win32 process | Зависание FFmpeg, отмена не работает | Общая абстракция, cancellation tests, reader strategy, process inspection |
| Unicode/пробелы в Windows command line | Не открываются реальные файлы | `CreateProcessW`, собственный quoting, package smoke в Unicode path |
| Неправильная лицензия/источник FFmpeg | Нельзя законно распространять bundle | Pin конкретной сборки, license/source review до Release |
| Изменение upstream downloads | Невоспроизводимые или падающие CI builds | Immutable URLs/revisions, SHA-256, кэш с повторной проверкой |
| Нет микрофона/GUI на hosted runner | CI зелёный при нерабочем реальном вводе | WAV streaming tests в CI + обязательный physical/VM checklist |
| Неподписанный EXE/ZIP | SmartScreen и недоверие пользователей | Явный unsigned статус, SHA-256, GitHub provenance и release notes |
| Регрессия Linux после рефакторинга | Ломается действующий AppImage | Сохранять POSIX backend и прогонять полный Linux-набор |

## 15. Решения, которые можно уточнить перед реализацией

Эти пять вопросов не блокируют старт по базовым допущениям, но влияют на объём и release process:

1. Достаточно ли Windows 10/11 x64 или требуется ARM64?
Достаточно x64
2. Нужны ли одновременно установщик и ZIP, либо достаточно одного формата?
Достаточно одного формата (ZIP)
3. Есть ли сертификат Authenticode/подключённый signing service для публичных релизов?
Нет
4. Должен ли tag автоматически создавать публичный Release или сначала требуется ручное одобрение?
Автоматически
5. Оставляем ли в Windows-поставке только `en-ru-uk`, как в AppImage, или нужен выбор дополнительных языковых пакетов?
Только en-ru (и для Linux-сборки так же)

**Решение по пункту 5:** поскольку upstream не публикует `en-ru.tzf.gz`, двухъязычная модель создаётся локально/в CI скриптом `tools/subset_tzf.py` по тому же принципу, что upstream `DROP_LANGS`: удаляются украинская `lang_embed` row, token block, vocabulary-sized output/embedding rows и tokenizer pieces. RU/EN quantized weights сохраняются. Результат детерминирован и проверен по SHA-256; это не переименование и не скрытие языка только в UI.