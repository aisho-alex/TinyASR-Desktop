#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DESKTOP="$ROOT/desktop"
BUILD_TYPE="${1:-Release}"
if [[ "$BUILD_TYPE" != "Release" ]]; then
    echo "Использование: $0 [Release]" >&2
    exit 2
fi

"$DESKTOP/build.sh" "$BUILD_TYPE"

APPDIR="$DESKTOP/build/AppDir"
DIST="$ROOT/dist"
BINARY="$DESKTOP/build/$BUILD_TYPE/TinyASRDesktop_artefacts/$BUILD_TYPE/TinyASR Desktop"
TOOL="$DESKTOP/build/tools/appimagetool-x86_64.AppImage"
TOOL_SHA256="b90f4a8b18967545fda78a445b27680a1642f1ef9488ced28b65398f2be7add2"
OUTPUT="$DIST/TinyASRDesktop-x86_64.AppImage"

if [[ ! -x "$TOOL" ]]; then
    mkdir -p "$(dirname "$TOOL")"
    curl -L --fail --silent --show-error \
        "https://github.com/AppImage/AppImageKit/releases/download/continuous/appimagetool-x86_64.AppImage" \
        -o "$TOOL"
    chmod +x "$TOOL"
fi
echo "$TOOL_SHA256  $TOOL" | sha256sum --check --status

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/lib" \
    "$APPDIR/usr/share/tinyasr-desktop/models" \
    "$APPDIR/usr/share/applications" \
    "$APPDIR/usr/share/metainfo" \
    "$APPDIR/usr/share/icons/hicolor/256x256/apps" \
    "$APPDIR/usr/share/licenses" "$DIST"

cp "$BINARY" "$APPDIR/usr/bin/TinyASRDesktop"
cp /usr/bin/ffmpeg /usr/bin/ffprobe "$APPDIR/usr/bin/"
cp "$ROOT/models/en-ru-uk.tzf" \
   "$ROOT/models/silero_vad.onnx" \
   "$ROOT/models/tinypar.tpar" \
   "$ROOT/models/tinylid.bin" \
   "$APPDIR/usr/share/tinyasr-desktop/models/"

LICENSE_DIR="$APPDIR/usr/share/licenses"
LICENSE_MANIFEST="$DESKTOP/build/AppDir-packages.txt"
LICENSE_ERRORS="$DESKTOP/build/AppDir-license-errors.txt"
: > "$LICENSE_MANIFEST"
: > "$LICENSE_ERRORS"

copy_package_license() {
    local source="$1" candidate query package canonical
    canonical="$(readlink -f "$source")"
    for candidate in "$source" "/usr$source" "$canonical" "/usr$canonical"; do
        [[ "$candidate" == /usr/* ]] || continue
        query="$(dpkg-query -S "$candidate" 2>/dev/null || true)"
        query="${query%%$'\n'*}"
        package="${query%%:*}"
        if [[ -n "$package" && -f "/usr/share/doc/$package/copyright" ]]; then
            cp "/usr/share/doc/$package/copyright" "$LICENSE_DIR/$package.copyright"
            printf '%s %s\n' "$package" "$source" >> "$LICENSE_MANIFEST"
            return 0
        fi
    done
    printf '%s\n' "$source" >> "$LICENSE_ERRORS"
}

declare -A COPIED_LIBRARIES=()
copy_library() {
    local source="$1" base name arrow target rest
    [[ -f "$source" ]] || return 0
    base="$(basename "$source")"
    case "$base" in
        libc.so.6|libm.so.6|libdl.so.2|libpthread.so.0|librt.so.1|ld-linux-x86-64.so.2)
            return 0
            ;;
    esac
    if [[ -n "${COPIED_LIBRARIES[$base]+x}" ]]; then
        return 0
    fi
    COPIED_LIBRARIES[$base]=1

    cp -L "$source" "$APPDIR/usr/lib/$base"
    if [[ "$source" == /lib/* || "$source" == /usr/* ]]; then
        copy_package_license "$source"
    fi

    while read -r name arrow target rest; do
        if [[ "$arrow" == "=>" && "$target" == /* ]]; then
            copy_library "$target"
        fi
    done < <(ldd "$source" 2>/dev/null)
}

copy_library "$BINARY"
copy_library /usr/bin/ffmpeg
copy_library /usr/bin/ffprobe

find_system_library() {
    ldconfig -p | awk -v name="$1" '$1 == name { print $NF }'
}

for soname in \
    libX11.so.6 libXext.so.6 libXinerama.so.1 libXrandr.so.2 libXcursor.so.1 \
    libXi.so.6 libXrender.so.1 libXfixes.so.3 libxcb.so.1 libXau.so.6 libXdmcp.so.6 \
    libGL.so.1 libEGL.so.1 libGLX.so.0 libOpenGL.so.0 libGLdispatch.so.0 \
    libgtk-3.so.0 libgdk-3.so.0 libpulse.so.0 libpipewire-0.3.so.0; do
    library="$(find_system_library "$soname")"
    if [[ -n "$library" ]]; then
        copy_library "$library"
    fi
done

if [[ -d /usr/lib/x86_64-linux-gnu/alsa-lib ]]; then
    cp -a /usr/lib/x86_64-linux-gnu/alsa-lib "$APPDIR/usr/lib/alsa-lib"
fi
if [[ -d /usr/lib/x86_64-linux-gnu/spa-0.2 ]]; then
    cp -a /usr/lib/x86_64-linux-gnu/spa-0.2 "$APPDIR/usr/lib/spa-0.2"
fi
while IFS= read -r -d '' plugin; do
    copy_package_license "$plugin"
done < <(find /usr/lib/x86_64-linux-gnu/alsa-lib /usr/lib/x86_64-linux-gnu/spa-0.2 -type f -print0 2>/dev/null)

sort -u "$LICENSE_MANIFEST" -o "$LICENSE_MANIFEST"
cp "$LICENSE_MANIFEST" "$LICENSE_DIR/bundled-packages.txt"
if [[ -s "$LICENSE_ERRORS" ]]; then
    echo "Не удалось найти copyright для bundled-файлов:" >&2
    sort -u "$LICENSE_ERRORS" >&2
    exit 1
fi

cp "$ROOT/LICENSE" "$APPDIR/usr/share/licenses/TinyASRDesktop.AGPL-3.0.txt"
cp "$ROOT/NOTICE.md" "$APPDIR/usr/share/licenses/NOTICE.md"
cp "$DESKTOP/packaging/SOURCES.md" "$APPDIR/usr/share/licenses/SOURCES.md"
cp "$ROOT/tinyasr/LICENSE" "$APPDIR/usr/share/licenses/TinyASR.GPL-3.0.txt"
cp "$ROOT/tinyasr/LICENSE-EXCEPTION.md" "$APPDIR/usr/share/licenses/TinyASR.LICENSE-EXCEPTION.md"
cp "$DESKTOP/build/$BUILD_TYPE/_deps/juce-src/LICENSE.md" "$APPDIR/usr/share/licenses/JUCE.LICENSE.md"
cp /usr/share/doc/ffmpeg/copyright "$APPDIR/usr/share/licenses/FFmpeg.copyright"

convert -background none "$DESKTOP/packaging/icon.svg" -resize 256x256 \
    "$APPDIR/tinyasr-desktop.png"
cp "$APPDIR/tinyasr-desktop.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/tinyasr-desktop.png"
cp "$DESKTOP/packaging/tinyasr-desktop.desktop" "$APPDIR/tinyasr-desktop.desktop"
cp "$DESKTOP/packaging/tinyasr-desktop.desktop" "$APPDIR/usr/share/applications/tinyasr-desktop.desktop"
cp "$DESKTOP/packaging/tinyasr-desktop.appdata.xml" "$APPDIR/usr/share/metainfo/org.tinyasr.Desktop.appdata.xml"
cp "$DESKTOP/packaging/AppRun" "$APPDIR/AppRun"
chmod +x "$APPDIR/AppRun" "$APPDIR/usr/bin/TinyASRDesktop" "$APPDIR/usr/bin/ffmpeg" "$APPDIR/usr/bin/ffprobe"

if [[ -n "$(find "$APPDIR" \( -name '*.gz' -o -path '*/.venv/*' \) -print -quit)" ]]; then
    echo "AppDir содержит запрещённые .gz или .venv" >&2
    exit 1
fi

rm -f "$OUTPUT" "$DIST/SHA256SUMS.txt"
APPIMAGE_EXTRACT_AND_RUN=1 "$TOOL" "$APPDIR" "$OUTPUT"
chmod +x "$OUTPUT"
(
    cd "$DIST"
    sha256sum "TinyASRDesktop-x86_64.AppImage" > SHA256SUMS.txt
)

SOURCE_STATE=clean
if [[ -n "$(git -C "$ROOT" status --porcelain --untracked-files=no)" ]]; then
    SOURCE_STATE=modified
fi
{
    echo "AppImage: $(basename "$OUTPUT")"
    echo "Desktop source revision: $(git -C "$ROOT" rev-parse HEAD)"
    echo "Desktop source state: $SOURCE_STATE"
    echo "Build platform: $(. /etc/os-release && echo "$PRETTY_NAME") x86_64"
    echo "Compiler: $(${CXX:-c++} --version | sed -n '1p')"
    echo "Rust: $(rustc --version)"
    echo "CMake: $(cmake --version | sed -n '1p')"
    echo "JUCE: 9.0.7"
    echo "JUCE archive SHA-256: f8f2f39c104f364e51a2e84eb66423e07cbb94bcf068a8b5c67aeb227108980b"
    echo "TinyASR submodule: $(git -C "$ROOT" submodule status tinyasr | awk '{print $1}')"
    echo "TinyASR local patch: patches/tinyasr-cdylib.patch (Python CLI cdylib only)"
    echo "FFmpeg: $(ffmpeg -version | sed -n '1p')"
    echo "FFmpeg package: $(dpkg-query -W -f='${Package}=${Version}' ffmpeg)"
    echo "appimagetool SHA-256: $TOOL_SHA256"
    echo "Bundled package copyrights: $(find "$APPDIR/usr/share/licenses" -maxdepth 1 -name '*.copyright' | wc -l)"
    echo "Models: en-ru-uk.tzf, silero_vad.onnx, tinypar.tpar, tinylid.bin (uncompressed, no .gz)"
    for model in en-ru-uk.tzf silero_vad.onnx tinypar.tpar tinylid.bin; do
        echo "Model SHA-256 $model: $(sha256sum "$ROOT/models/$model" | awk '{print $1}')"
    done
} > "$DIST/build-info.txt"

echo "Готово: $OUTPUT"
echo "Контрольные суммы: $DIST/SHA256SUMS.txt"
