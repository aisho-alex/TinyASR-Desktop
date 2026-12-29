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

copy_package_license() {
    local source="$1" package
    package="$(dpkg-query -S "$source" 2>/dev/null || true)"
    package="${package%%:*}"
    if [[ -n "$package" && -f "/usr/share/doc/$package/copyright" ]]; then
        cp "/usr/share/doc/$package/copyright" "$APPDIR/usr/share/licenses/$package.copyright"
    fi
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
    copy_package_license "$source"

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

cp "$ROOT/LICENSE" "$APPDIR/usr/share/licenses/TinyASRDesktop.AGPL-3.0.txt"
cp "$ROOT/NOTICE.md" "$APPDIR/usr/share/licenses/NOTICE.md"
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

{
    echo "AppImage: $(basename "$OUTPUT")"
    echo "JUCE: 9.0.7"
    echo "TinyASR submodule: $(git -C "$ROOT" submodule status tinyasr | awk '{print $1}')"
    echo "FFmpeg: $(ffmpeg -version | sed -n '1p')"
    echo "appimagetool SHA-256: $TOOL_SHA256"
    echo "Models: en-ru-uk.tzf, silero_vad.onnx, tinypar.tpar, tinylid.bin (uncompressed, no .gz)"
} > "$DIST/build-info.txt"

echo "Готово: $OUTPUT"
echo "Контрольные суммы: $DIST/SHA256SUMS.txt"
