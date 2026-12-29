# Тестирование TinyASR Desktop

Дата последней полной проверки: **29.12.2026**. Тесты desktop runtime и integration-конвейера не используют Python.

## Автоматические тесты

### Быстрый набор

```bash
cd desktop
./build.sh Release
./test.sh Release
```

По умолчанию CTest запускает:

- `unit.core` — соединение слов и `join`, одиночные/двойные переносы, UTF-8 JSON round-trip, ошибки JSON, события `partial`/`commit`/`replace`/`eou`, финальный Stop, таймкоды/длительности и resource resolver;
- `unit.history` — миграцию `user_version=1`, фактические ASR-параметры в `parameters_json`, WAL-персистентность и перезапуск, NULL-метаданные, экранирование `%`/`_`, поиск, фильтры/период, удаление, очистку, повреждённую БД и неподдерживаемую новую версию;
- `unit.settings` — диапазоны, NaN, длину полей, Unicode/переносы, сохранение и повреждённый XML;
- `integration.media` — WAV, FFprobe, порционный float32 PCM, ограничение длительности, отмену до/после PCM, тишину, повреждённые/отсутствующие файлы, отсутствующие FFmpeg/FFprobe и stderr ошибочного процесса.

Быстрые тесты используют изолированные файлы в `build/<тип>/Testing/` и временных каталогах, не изменяя пользовательские историю и настройки.

### Speech/streaming/lifecycle integration

Для полного набора нужны два реальных speech WAV: русский и английский. Пути и ожидаемые подстроки задаются при configure:

```bash
./build.sh Release \
  -DTINYASR_TEST_RUSSIAN=/path/to/russian.wav \
  -DTINYASR_TEST_ENGLISH=/path/to/english.wav \
  -DTINYASR_TEST_RUSSIAN_TEXT=достопримечательности \
  -DTINYASR_TEST_ENGLISH_TEXT='authorization certificates'
./test.sh Release
```

`integration.speech` последовательно проверяет:

- загрузку модели и auto/ручной язык;
- русский Common Voice sample и английский sample;
- WAV, созданные через FFmpeg MP3 и MP4 с аудиодорожкой;
- streaming с auto detection, partial/EOU и корректным Stop;
- видео без аудио и остальные ошибки FFmpeg;
- отмену короткого и длительного файла с ожидаемым кодом `130`;
- запрет duplicate start, монотонный прогресс, повторные запуски после отмены и быстрое уничтожение активного worker.

Промежуточные MP3/MP4 и JSON создаются в `build/<тип>/Testing/speech-integration/`. Отдельные smoke-executables остаются доступны для ручной диагностики (`TinyASRAsrSmoke`, `TinyASRStreamingSmoke`, `TinyASRMediaSmoke`, `TinyASRWorkerLifecycleSmoke`).

### Sanitizers

ASan/UBSan-сборка создаётся отдельно от Release:

```bash
cmake -S . -B build/ASan -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
  -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer' \
  -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer' \
  -DCMAKE_EXE_LINKER_FLAGS='-fsanitize=address,undefined' \
  -DTINYASR_TEST_RUSSIAN=/path/to/russian.wav \
  -DTINYASR_TEST_ENGLISH=/path/to/english.wav
cmake --build build/ASan --parallel 4
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build/ASan --output-on-failure --parallel 1
```

29.12.2026 оба набора прошли под ASan/UBSan: ошибок памяти, leaks и undefined behavior не обнаружено. Debug-прогон также выявил неявное преобразование UTF-8 описаний ресурсов через ASCII-конструктор JUCE; оно исправлено, повторный прогон чистый.

Дополнительно выполнен ThreadSanitizer-прогон:

```bash
cmake -S . -B build/TSan -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
  -DCMAKE_C_FLAGS='-fsanitize=thread -fno-omit-frame-pointer' \
  -DCMAKE_CXX_FLAGS='-fsanitize=thread -fno-omit-frame-pointer' \
  -DCMAKE_EXE_LINKER_FLAGS='-fsanitize=thread' \
  -DTINYASR_TEST_RUSSIAN=/path/to/russian.wav \
  -DTINYASR_TEST_ENGLISH=/path/to/english.wav
cmake --build build/TSan --parallel 4
setarch "$(uname -m)" -R env \
  TSAN_OPTIONS=halt_on_error=1:second_deadlock_stack=1:suppressions="$PWD/tests/tsan.supp" \
  ctest --test-dir build/TSan --output-on-failure --parallel 1
```

`setarch -R` нужен на этом ПК из-за `unexpected memory mapping` при случайном ASLR в runtime TSan. В `tests/tsan.supp` подавлены только символы неинструментированной Rust Release-библиотеки TinyASR: её внутренние atomic-операции не создают TSan happens-before и дают ложные предупреждения. C++ desktop/worker/UI-границы остаются инструментированными. TSan дополнительно выявил преждевременное разрушение `condition_variable` в самом `AsrSmoke`; тест теперь дожидается выхода worker из callback. Полный повторный набор прошёл.

## Offline-проверка

Сетевая изоляция через `unshare` на текущем ПК запрещена системной политикой. Поэтому integration дополнительно запускался двумя независимыми способами:

1. `LD_PRELOAD`-заглушка запрещала создание IPv4/IPv6 sockets (`AF_INET`/`AF_INET6`), разрешая локальные Unix sockets. Русский файл с auto detection распознался полностью.
2. `strace -f -e trace=network` на английском auto-распознавании не зафиксировал `AF_INET`, `connect`, `sendto` или `sendmsg`.

Таким образом файловый конвейер, модели, tinylid и FFmpeg работают без сетевого доступа и не пытаются обратиться к сети.

## Ручной UI checklist

Проверки выполнялись под X11/Xvfb с отдельными `TINYASR_SETTINGS_FILE` и `TINYASR_HISTORY_FILE`.

| Сценарий | Результат |
|---|---|
| Светлая системная тема: вкладки, поля, русский UTF-8 | Пройдено |
| Тёмная системная тема: читаемость всех основных компонентов | Пройдено |
| `Ctrl+F`: переход в «Историю» и фокус поиска | Пройдено |
| `Ctrl+R`: переход в «Микрофон», Start, повторное нажатие Stop | Пройдено |
| `Ctrl+O`, `Ctrl+C`, `Esc` с подтверждением отмены | Пройдено; editor `Ctrl+C` не перехватывается |
| Файл: выбор/`--open`, auto, прогресс, результат, история | Пройдено |
| Микрофон: PipeWire input, уровень, partial/EOU, Stop, история | Пройдено |
| TXT/JSON, таймкоды, formatted JSON, копирование | Пройдено |
| Поиск/фильтры/удаление/очистка истории и перезапуск | Пройдено |
| Сохранение настроек/вкладки/панелей, применение только в idle | Пройдено |
| Отмена короткого/длительного файла и повторный Start | Пройдено |
| `WM_DELETE_WINDOW` во время длительной транскрибации | Пройдено, быстрое завершение без зависания |
| AppImage вне проекта при скрытом developer `models/` | Пройдено для файла и микрофона |
| Package licenses, `SOURCES.md`, model/build metadata | Все bundled copyrights разрешены, SHA-256 проверен |
| Сохранение фактических настроек в `parameters_json` | Пройдено regression test и SQLite smoke |

Известных неисправленных ошибок в текущем объёме нет. Вспомогательные X11-скрипты и снимки остаются test infrastructure и не входят в AppImage.
