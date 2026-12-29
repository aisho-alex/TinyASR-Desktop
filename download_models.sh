#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PACK="${1:-en-ru-uk}"

if [[ -z "$PACK" || "$PACK" == *[!A-Za-z0-9_-]* ]]; then
    echo "Использование: $0 [языковой-пакет], например: $0 en-ru-uk" >&2
    exit 2
fi
if [[ ! -x "$ROOT/.venv/bin/hf" ]]; then
    echo "Не найден $ROOT/.venv/bin/hf. Сначала установите requirements.txt в .venv." >&2
    exit 1
fi

# Не используем глобальный HF_HOME: все загрузки и кэш остаются внутри проекта.
export HF_HOME="$ROOT/.cache/huggingface"
export HF_HUB_DISABLE_XET=1

cd "$ROOT"
.venv/bin/hf download TelegramMessenger/TinyASR \
    "models/$PACK.tzf.gz" \
    models/silero_vad.onnx.gz \
    models/tinypar.tpar.gz \
    models/tinylid.bin.gz \
    --local-dir "$ROOT"

gzip -dkf \
    "models/$PACK.tzf.gz" \
    models/silero_vad.onnx.gz \
    models/tinypar.tpar.gz \
    models/tinylid.bin.gz

echo "Готово: $ROOT/models/$PACK.tzf"
