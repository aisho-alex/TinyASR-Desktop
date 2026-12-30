# Local TinyASR

[Русский](README.md) | **English**

Local transcription with [TelegramMessenger/TinyASR](https://huggingface.co/TelegramMessenger/TinyASR) through the official Rust/C library. The project includes a standalone Python CLI and a self-contained C++/JUCE application, TinyASR Desktop. No network connection is required during transcription.

The bundled **en-ru** language pack supports English and Russian. INT4 inference runs on the CPU; CUDA, PyTorch, and GPUs are not used.

## Quick start

```bash
# Automatically detect en/ru from the first 30 seconds
.venv/bin/python transcribe.py /path/to/audio.mp3

# Explicitly select Russian
.venv/bin/python transcribe.py voice.ogg --language ru

# Save the transcript
.venv/bin/python transcribe.py voice.wav -l ru -o result.txt

# JSON with word timestamps
.venv/bin/python transcribe.py voice.m4a -l ru --json -o result.json
```

FFmpeg supports WAV, MP3, M4A, OGG, FLAC, and video files with an audio track. Audio is automatically converted to mono float32 PCM at 16 kHz.

Additional options:

- `--beam 1` — faster greedy decoding; the default `--beam 4` provides higher accuracy;
- `--threads N` — number of CPU threads, up to 4 by default;
- `--no-paragraphs` — disable paragraph segmentation with tinypar;
- `--title`, `--description`, `--caption` — context that can improve recognition of names and terminology;
- `--model`, `--models-dir`, `--library` — custom component paths.

Full CLI help:

```bash
.venv/bin/python transcribe.py --help
```

## TinyASR Desktop

The `desktop/` directory contains a complete C++/JUCE application with file and microphone transcription, a shared result view with TXT/JSON export, SQLite history, advanced settings, system themes, and local keyboard shortcuts. Desktop uses the TinyASR C API directly: Python, `.venv`, and `transcribe.py` are not included in its runtime or AppImage. The CLI remains a standalone tool.

```bash
./desktop/build.sh Release
./desktop/run.sh Release

# Self-contained AppImage with models and FFmpeg
./desktop/package_appimage.sh Release
./dist/TinyASRDesktop-x86_64.AppImage

# Open a file directly without a native dialog
./dist/TinyASRDesktop-x86_64.AppImage --open /path/to/audio.mp3
```

### Windows 10/11 x64

A native MSVC/Rust build and self-contained ZIP package are available. [Release v0.1.0 with en-ru](https://github.com/aisho-alex/TinyASR-Desktop/releases/tag/v0.1.0) has been published. [Windows CI](https://github.com/aisho-alex/TinyASR-Desktop/actions/runs/52742781961) verified the build, full CTest suite, and package smoke test. The manual GUI/WASAPI checklist has not yet been completed.

To build from source, install MSVC 2022, CMake, Rust 1.96.0, 7-Zip, and Python 3:

```powershell
rustup default 1.96.0
rustup target add x86_64-pc-windows-msvc

./desktop/build_windows.ps1 -BuildType Release
./desktop/test_windows.ps1 -BuildType Release
./desktop/package_windows.ps1 -BuildType Release -SkipBuild
./desktop/test_windows_package.ps1 -PackageZip ./dist/TinyASRDesktop-0.1.0-windows-x64.zip
```

The ZIP contains `TinyASRDesktop.exe`, FFmpeg/FFprobe, models, and licenses. Python and network access are not required at application runtime. Public ZIP packages are not signed with Authenticode, so Windows SmartScreen may display a warning. GitHub Actions automatically creates a release for a `v<version>` tag.

```text
TinyASRDesktop.exe --open C:\path\to\audio.mp3
```

Dependencies, configure/build/test/package commands, thread architecture, data formats, and reproducible builds are documented in [`desktop/README.md`](desktop/README.md). Automated and manual checks are described in [`desktop/TESTING.md`](desktop/TESTING.md). Locally built images and their metadata are stored in `dist/`:

- `TinyASRDesktop-x86_64.AppImage` — self-contained Linux x86_64 executable;
- `SHA256SUMS.txt` — checksum file, verified with `cd dist && sha256sum -c SHA256SUMS.txt`;
- `build-info.txt` — source revisions, tool versions, and SHA-256 hashes of bundled models.

By default, history and settings are stored in `~/.local/share/TinyASR/` and `~/.config/TinyASR/` respectively on Linux. On Windows, they are stored in `%LOCALAPPDATA%\TinyASR\history.sqlite3` and `%APPDATA%\TinyASR\settings.properties`. Backup and removal instructions are included in the desktop documentation.

## Project structure

- `models/` — `.tzf` weights, Silero VAD, tinylid, and tinypar; `en-ru.tzf` is deterministically generated from the pinned upstream `en-ru-uk` model by `tools/subset_tzf.py`; compressed `.gz` files for auxiliary models are also retained;
- `.venv/` — isolated Python dependencies;
- `tinyasr/` — upstream submodule for the official Rust library;
- `patches/tinyasr-cdylib.patch` — local patch for building the `.so` library;
- `tinyasr/target/release/` — Rust build output;
- `lib/libtinyasr.so` — shared library loaded by the CLI;
- `desktop/` — C++/JUCE application sources and build scripts;
- `desktop/packaging/windows/` — Windows ZIP lock manifest, dependencies, and licenses;
- `.github/workflows/windows.yml` — Windows build/test/package workflow and automatic tagged releases;
- `docs/UI_PLAN.md` — detailed desktop development plan;
- `transcribe.py` — CLI implemented with `ctypes` and NumPy;
- `download_models.sh` — downloads language packs from Hugging Face and generates `en-ru`;
- `tools/subset_tzf.py` — removes language-specific token blocks and rows from TZF without changing the retained quantized weights;
- `requirements.txt` — pinned Python package versions.

## Other languages

For example, French and German:

```bash
./download_models.sh fr-de
.venv/bin/python transcribe.py audio.mp3 --model models/fr-de.tzf --language de
```

The package name must match a file in the [model catalog](https://huggingface.co/TelegramMessenger/TinyASR/tree/main/models). One language is selected per transcription. With `--language auto`, tinylid chooses only among the languages available in the loaded `.tzf` package.

## Rebuilding the library

Runtime requires only the prebuilt `lib/libtinyasr.so`, `.venv`, and system FFmpeg. Rebuilding additionally requires Rust/Cargo:

```bash
cd tinyasr
cargo build --release --features c-api
cp target/release/libtinyasr.so ../lib/libtinyasr.so
cd ..
```

The local `tinyasr/Cargo.toml` adds `cdylib` to the crate types because upstream builds only a static library by default. This change is preserved in `patches/tinyasr-cdylib.patch`; after a clean submodule checkout, apply it with `cd tinyasr && git apply ../patches/tinyasr-cdylib.patch`.

To reinstall Python dependencies:

```bash
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
```

## Licenses

Project code is licensed under **AGPL-3.0-or-later**; the full text is available in `LICENSE`. This is compatible with TinyASR under GPL-3.0-or-later through GPLv3 section 13 and with the open-source JUCE 9 option under AGPLv3.

TinyASR and its models retain GPL-3.0-or-later with an additional app store exception. JUCE remains available under AGPLv3 or a commercial license. Third-party components are not relicensed; see `NOTICE.md`, `tinyasr/LICENSE`, and `tinyasr/LICENSE-EXCEPTION.md` for details. When distributing the application, you must comply with every component's terms and provide the corresponding source code.
