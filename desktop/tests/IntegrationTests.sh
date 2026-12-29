#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 6 ]]; then
    echo "Использование: $0 BUILD_DIR RUSSIAN_WAV ENGLISH_WAV WORK_DIR RUSSIAN_TEXT ENGLISH_TEXT" >&2
    exit 2
fi

BUILD_DIR="$(realpath "$1")"
RUSSIAN="$(realpath "$2")"
ENGLISH="$(realpath "$3")"
WORK="$4"
RUSSIAN_TEXT="$5"
ENGLISH_TEXT="$6"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
MODELS="$ROOT/models"
ASR="$BUILD_DIR/TinyASRAsrSmoke"
STREAMING="$BUILD_DIR/TinyASRStreamingSmoke"
MEDIA="$BUILD_DIR/TinyASRMediaSmoke"
LIFECYCLE="$BUILD_DIR/TinyASRWorkerLifecycleSmoke"

for executable in "$ASR" "$STREAMING" "$MEDIA" "$LIFECYCLE"; do
    [[ -x "$executable" ]] || { echo "Не найден тестовый executable: $executable" >&2; exit 1; }
done
for input in "$RUSSIAN" "$ENGLISH" "$MODELS/en-ru-uk.tzf"; do
    [[ -f "$input" ]] || { echo "Не найден integration fixture: $input" >&2; exit 1; }
done

rm -rf "$WORK"
mkdir -p "$WORK"
MP3="$WORK/russian.mp3"
MP4="$WORK/russian.mp4"
NO_AUDIO="$WORK/no-audio.mp4"
LONG="$WORK/long.mp3"

ffmpeg -nostdin -v error -y -i "$RUSSIAN" -codec:a libmp3lame -b:a 96k "$MP3"
ffmpeg -nostdin -v error -y -f lavfi -i color=c=black:s=64x64:r=10 -i "$RUSSIAN" \
    -c:v libx264 -preset ultrafast -pix_fmt yuv420p -c:a aac -shortest "$MP4"
ffmpeg -nostdin -v error -y -f lavfi -i color=c=black:s=64x64:r=10 -t 0.2 \
    -an -c:v libx264 -preset ultrafast -pix_fmt yuv420p "$NO_AUDIO"
ffmpeg -nostdin -v error -y -stream_loop 7 -i "$RUSSIAN" -codec:a libmp3lame -b:a 64k "$LONG"

echo "[integration] FFmpeg decoding and error paths"
"$MEDIA" "$WORK/media" "$NO_AUDIO"

file_test() {
    local input="$1" language="$2" expected_language="$3" expected_text="$4" output="$5"
    echo "[integration] file: $(basename "$input"), language=$language"
    "$ASR" "$input" --models-dir "$MODELS" --language "$language" --threads 2 \
        --expect-language "$expected_language" --expect-text "$expected_text" > "$WORK/$output.json"
}

file_test "$RUSSIAN" auto ru "$RUSSIAN_TEXT" russian-auto
file_test "$RUSSIAN" ru ru "$RUSSIAN_TEXT" russian-manual
file_test "$ENGLISH" auto en "$ENGLISH_TEXT" english-auto
file_test "$MP3" ru ru "$RUSSIAN_TEXT" russian-mp3
file_test "$MP4" auto ru "$RUSSIAN_TEXT" russian-mp4

echo "[integration] streaming Russian auto"
"$STREAMING" "$RUSSIAN" --models-dir "$MODELS" --language auto --threads 2 --events \
    --expect-language ru --expect-text "$RUSSIAN_TEXT" > "$WORK/streaming-ru.json"
echo "[integration] streaming English auto"
"$STREAMING" "$ENGLISH" --models-dir "$MODELS" --language auto --threads 2 --events \
    --expect-language en --expect-text "$ENGLISH_TEXT" > "$WORK/streaming-en.json"

echo "[integration] long-file cancellation"
set +e
"$ASR" "$LONG" --models-dir "$MODELS" --language ru --threads 2 --cancel-after 0.2 \
    > "$WORK/cancelled.out" 2> "$WORK/cancelled.err"
status=$?
set -e
if [[ $status -ne 130 ]]; then
    echo "Ожидался код отмены 130, получен $status" >&2
    cat "$WORK/cancelled.err" >&2
    exit 1
fi

echo "[integration] worker cancellation/restart/fast destruction"
"$LIFECYCLE" "$RUSSIAN" "$LONG" "$MODELS"

echo "PASS: model auto/manual, RU/EN, WAV/MP3/MP4, streaming, FFmpeg errors and worker lifecycle"
