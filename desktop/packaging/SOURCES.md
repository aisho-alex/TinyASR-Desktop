# Сведения об исходном коде

Этот AppImage собирается из исходного пакета TinyASR Desktop. Точная ревизия desktop, версии инструментов и SHA-256 моделей записываются в соседний `dist/build-info.txt` при упаковке.

- **TinyASR Desktop:** каталоги `desktop/`, `docs/` и файлы `LICENSE`/`NOTICE.md` исходного пакета. Повторяемые команды находятся в `desktop/README.md`. При распространении AppImage отдельно от исходного пакета необходимо предоставить соответствующие исходники или действующее письменное предложение исходного кода согласно применимым лицензиям.
- **TinyASR:** https://github.com/dkaraush/tinyasr.git, submodule-ревизия указана в `build-info.txt`. В исходном пакете есть `patches/tinyasr-cdylib.patch`; он добавляет только `cdylib` для отдельного Python CLI и не изменяет алгоритмы статической desktop-библиотеки.
- **JUCE 9.0.7:** https://github.com/juce-framework/JUCE/releases/download/9.0.7/juce-9.0.7-linux.zip; SHA-256 архива зафиксирован в `desktop/CMakeLists.txt`.
- **FFmpeg/FFprobe и системные библиотеки:** бинарные пакеты Ubuntu, версии определяет build host. Пакет FFmpeg указан в `build-info.txt`, полный список пакетов — в `usr/share/licenses/bundled-packages.txt`. Исходники получаются из configured Ubuntu source repositories, например `apt-get source ffmpeg` при включённом `deb-src`.
- **Модели:** `en-ru.tzf`, `silero_vad.onnx`, `tinypar.tpar`, `tinylid.bin`; `en-ru.tzf` создаётся из pinned upstream `en-ru-uk.tzf` через `tools/subset_tzf.py`, а SHA-256 и upstream-лицензии сопровождают поставку.

Файлы `*.copyright`, `JUCE.LICENSE.md`, `TinyASR.GPL-3.0.txt`, `TinyASR.LICENSE-EXCEPTION.md`, `NOTICE.md` и AGPL-текст находятся рядом с этим документом в `usr/share/licenses/`.
