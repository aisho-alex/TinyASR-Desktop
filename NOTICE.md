# Лицензии и сторонние компоненты

Программный код TinyASR Desktop и вспомогательного CLI в этом проекте распространяется по **GNU Affero General Public License v3.0 or later** (`AGPL-3.0-or-later`). Полный текст находится в `LICENSE`.

Этот выбор совместим с основными компонентами:

- **TinyASR, языковой пакет en-ru, tinylid и tinypar** — `GPL-3.0-or-later` с дополнительным разрешением для app stores. Раздел 13 GPLv3 прямо разрешает связывание с кодом AGPLv3. `en-ru.tzf` является производной pinned upstream `en-ru-uk.tzf`, созданной `tools/subset_tzf.py` без изменения RU/EN весов. Исходные тексты: `tinyasr/LICENSE` и `tinyasr/LICENSE-EXCEPTION.md`.
- **Silero VAD** — отдельный upstream-компонент с лицензией MIT; исходный проект: https://github.com/snakers4/silero-vad. Его включение не меняет лицензии TinyASR или приложения.
- **JUCE 9.0.7** — `AGPL-3.0-or-later` либо коммерческая лицензия JUCE. В этой open-source конфигурации используется AGPLv3. Текст уведомления: `LICENSE.md` в исходниках JUCE.
- **FFmpeg/FFprobe** — лицензия зависит от конфигурации конкретной сборки. Базовые части обычно используют `LGPL-2.1-or-later`, но Ubuntu-сборка в текущем AppImage собрана с `--enable-gpl` и GPL-компонентами. Полные условия и копирайты находятся в `FFmpeg.copyright`/`ffmpeg.copyright` внутри AppImage; не следует считать любую сборку FFmpeg автоматически LGPL.
- **SQLite** — public domain.
- **ALSA** — преимущественно `LGPL-2.1-or-later`; **PipeWire** — MIT; **GTK/GLib** — `LGPL-2.1-or-later`; **X11 и остальные системные библиотеки** — их собственные лицензии. Для каждого bundled Debian/Ubuntu-пакета соответствующий `*.copyright` включается в AppImage, а список пакетов сохраняется в `bundled-packages.txt`.

Windows ZIP использует отдельную статическую essentials-сборку FFmpeg от gyan.dev `2026-12-24-git-2e805fa820` под GPLv3, а не Ubuntu binaries. Её `LICENSE`, полный build configuration и список внешних библиотек сохраняются в `licenses/FFmpeg.README.txt`; source commit и archive hash зафиксированы в `desktop/packaging/windows/dependencies.lock.json`. Windows SQLite собирается из официального pinned amalgamation 3.51.1. Уведомления Silero VAD MIT, SQLite, JUCE, TinyASR и сведения об исходниках входят в `licenses/` ZIP. Проект продолжает использовать open-source AGPLv3-вариант JUCE; при другой схеме лицензирования может потребоваться коммерческая лицензия JUCE.

В AppImage все уведомления находятся в `usr/share/licenses/`: полные лицензии приложения/TinyASR/JUCE, `FFmpeg.copyright`, package copyrights, `bundled-packages.txt` и `SOURCES.md` со сведениями о соответствующем исходном коде. Точные ревизии и контрольные суммы моделей записываются в `dist/build-info.txt`.

Сторонние компоненты не перелицензируются этим проектом. Их копирайты, условия и уведомления сохраняются. При распространении приложения необходимо соблюдать условия каждого компонента, включая предоставление соответствующего исходного кода или действующего предложения исходного кода. Коммерческое распространение с другой лицензией приложения может потребовать коммерческой лицензии JUCE и отдельной проверки остальных компонентов.
