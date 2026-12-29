#!/usr/bin/env python3
"""Локальная транскрибация аудио через TinyASR (ctypes + FFmpeg)."""

from __future__ import annotations

import argparse
import ctypes as C
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from typing import Iterator

import numpy as np

ROOT = Path(__file__).resolve().parent
SAMPLE_RATE = 16_000
CHUNK_SECONDS = 30


class TinyASRError(RuntimeError):
    pass


def _path_bytes(path: Path) -> bytes:
    return os.fsencode(str(path.resolve()))


def _byte_buffer(data: bytes) -> C.Array:
    return (C.c_uint8 * len(data)).from_buffer_copy(data)


class TinyASR:
    def __init__(
        self,
        model_path: Path,
        models_dir: Path,
        library_path: Path,
        threads: int = 4,
        paragraphs: bool = True,
    ) -> None:
        self.model_path = model_path.resolve()
        self.models_dir = models_dir.resolve()
        self.vad_path = self.models_dir / "silero_vad.onnx"
        self.para_path = self.models_dir / "tinypar.tpar"
        self.lid_path = self.models_dir / "tinylid.bin"

        required = [library_path, self.model_path, self.vad_path]
        if paragraphs:
            required.append(self.para_path)
        missing = [str(path) for path in required if not path.is_file()]
        if missing:
            raise TinyASRError("Не найдены файлы: " + ", ".join(missing))

        self.lib = C.CDLL(str(library_path.resolve()))
        self._configure_api()

        self.model = C.c_void_p()
        self.file = C.c_void_p()
        self._model = self._load_model(paragraphs, threads)
        self.languages = self._languages()

    def _configure_api(self) -> None:
        lib = self.lib
        lib.tinyasr_version.argtypes = []
        lib.tinyasr_version.restype = C.c_uint32
        lib.tinyasr_load_file.argtypes = [
            C.c_char_p,
            C.c_char_p,
            C.c_char_p,
            C.c_size_t,
        ]
        lib.tinyasr_load_file.restype = C.c_void_p
        lib.tinyasr_set_para_file.argtypes = [
            C.c_void_p,
            C.c_char_p,
            C.c_char_p,
            C.c_size_t,
        ]
        lib.tinyasr_set_para_file.restype = C.c_int
        lib.tinyasr_set_threads.argtypes = [C.c_void_p, C.c_uint32]
        lib.tinyasr_set_threads.restype = None
        lib.tinyasr_free.argtypes = [C.c_void_p]
        lib.tinyasr_free.restype = None
        lib.tinyasr_lang_count.argtypes = [C.c_void_p]
        lib.tinyasr_lang_count.restype = C.c_uint32
        lib.tinyasr_lang.argtypes = [C.c_void_p, C.c_uint32]
        lib.tinyasr_lang.restype = C.c_char_p

        lib.tinyasr_file_new.argtypes = [
            C.c_void_p,
            C.c_char_p,
            C.c_uint32,
            C.c_char_p,
            C.c_size_t,
        ]
        lib.tinyasr_file_new.restype = C.c_void_p
        lib.tinyasr_file_push.argtypes = [
            C.c_void_p,
            C.POINTER(C.c_float),
            C.c_size_t,
        ]
        lib.tinyasr_file_push.restype = None
        lib.tinyasr_file_finish.argtypes = [C.c_void_p]
        lib.tinyasr_file_finish.restype = None
        lib.tinyasr_file_next.argtypes = [C.c_void_p]
        lib.tinyasr_file_next.restype = C.c_char_p
        lib.tinyasr_file_set_context.argtypes = [
            C.c_void_p,
            C.c_char_p,
            C.c_char_p,
            C.c_char_p,
            C.c_float,
        ]
        lib.tinyasr_file_set_context.restype = None
        lib.tinyasr_file_free.argtypes = [C.c_void_p]
        lib.tinyasr_file_free.restype = None

        lib.tinylid_load.argtypes = [C.POINTER(C.c_uint8), C.c_size_t]
        lib.tinylid_load.restype = C.c_void_p
        lib.tinylid_free.argtypes = [C.c_void_p]
        lib.tinylid_free.restype = None
        lib.tinylid_set_vad.argtypes = [
            C.c_void_p,
            C.POINTER(C.c_uint8),
            C.c_size_t,
        ]
        lib.tinylid_set_vad.restype = C.c_int32
        lib.tinylid_detect.argtypes = [
            C.c_void_p,
            C.POINTER(C.c_float),
            C.c_size_t,
            C.c_char_p,
            C.c_char_p,
            C.c_size_t,
            C.POINTER(C.c_float),
        ]
        lib.tinylid_detect.restype = C.c_int32

    @staticmethod
    def _error_buffer() -> C.Array:
        return C.create_string_buffer(2048)

    @staticmethod
    def _error_text(buffer: C.Array) -> str:
        return buffer.value.decode("utf-8", errors="replace") or "неизвестная ошибка TinyASR"

    def _load_model(self, paragraphs: bool, threads: int) -> C.c_void_p:
        error = self._error_buffer()
        model = self.lib.tinyasr_load_file(
            _path_bytes(self.model_path),
            _path_bytes(self.vad_path),
            error,
            len(error),
        )
        if not model:
            raise TinyASRError("Не удалось загрузить модель: " + self._error_text(error))

        self.model = C.c_void_p(model)
        if paragraphs:
            if not self.lib.tinyasr_set_para_file(
                self.model, _path_bytes(self.para_path), error, len(error)
            ):
                raise TinyASRError("Не удалось загрузить tinypar: " + self._error_text(error))
        self.lib.tinyasr_set_threads(self.model, max(1, threads))
        return self.model

    def _languages(self) -> list[str]:
        count = self.lib.tinyasr_lang_count(self.model)
        result = []
        for index in range(count):
            value = self.lib.tinyasr_lang(self.model, index)
            if value:
                result.append(value.decode("utf-8"))
        return result

    def detect_language(self, audio: np.ndarray) -> tuple[str, float]:
        if not self.lid_path.is_file():
            raise TinyASRError(f"Для автоопределения языка нужен {self.lid_path}")
        if audio.size == 0:
            raise TinyASRError("Аудиодорожка пуста")

        lid_data = self.lid_path.read_bytes()
        lid_buffer = _byte_buffer(lid_data)
        lid = self.lib.tinylid_load(lid_buffer, len(lid_data))
        if not lid:
            raise TinyASRError("Не удалось загрузить tinylid.bin")
        try:
            vad_data = self.vad_path.read_bytes()
            vad_buffer = _byte_buffer(vad_data)
            if self.lib.tinylid_set_vad(lid, vad_buffer, len(vad_data)) != 0:
                raise TinyASRError("Не удалось передать Silero VAD в tinylid")

            samples = np.ascontiguousarray(audio, dtype=np.float32)
            lang = C.create_string_buffer(32)
            probability = C.c_float()
            candidates = ",".join(self.languages).encode("ascii")
            status = self.lib.tinylid_detect(
                lid,
                samples.ctypes.data_as(C.POINTER(C.c_float)),
                samples.size,
                candidates,
                lang,
                len(lang),
                C.byref(probability),
            )
            if status != 1:
                raise TinyASRError("Речь не обнаружена; укажите язык через --language")
            return lang.value.decode("ascii"), float(probability.value)
        finally:
            self.lib.tinylid_free(lid)

    def transcribe(
        self,
        audio_path: Path,
        language: str,
        beam: int,
        title: str | None = None,
        description: str | None = None,
        caption: str | None = None,
        context_score: float = 1.5,
    ) -> tuple[str, float | None, list[dict]]:
        probability: float | None = None
        if language == "auto":
            sample = decode_audio(audio_path, max_seconds=30)
            language, probability = self.detect_language(sample)
        elif language not in self.languages:
            supported = ", ".join(self.languages)
            raise TinyASRError(f"Язык {language!r} не поддерживается моделью. Доступны: {supported}")

        error = self._error_buffer()
        file_ptr = self.lib.tinyasr_file_new(
            self.model, language.encode("ascii"), beam, error, len(error)
        )
        if not file_ptr:
            raise TinyASRError("Не удалось создать транскрибацию: " + self._error_text(error))
        self.file = C.c_void_p(file_ptr)
        try:
            if any((title, description, caption)):
                self.lib.tinyasr_file_set_context(
                    self.file,
                    title.encode("utf-8") if title else None,
                    description.encode("utf-8") if description else None,
                    caption.encode("utf-8") if caption else None,
                    context_score,
                )

            words: list[dict] = []
            for chunk in iter_audio(audio_path):
                self.lib.tinyasr_file_push(
                    self.file,
                    chunk.ctypes.data_as(C.POINTER(C.c_float)),
                    chunk.size,
                )
                self._drain(words)
            self.lib.tinyasr_file_finish(self.file)
            self._drain(words)
            return language, probability, words
        finally:
            self.lib.tinyasr_file_free(self.file)
            self.file = C.c_void_p()

    def _drain(self, words: list[dict]) -> None:
        while True:
            raw = self.lib.tinyasr_file_next(self.file)
            if raw is None:
                return
            batch = json.loads(raw.decode("utf-8"))
            if not isinstance(batch, list):
                raise TinyASRError("TinyASR вернул неожиданный формат результата")
            words.extend(batch)

    def close(self) -> None:
        if self.file:
            self.lib.tinyasr_file_free(self.file)
            self.file = C.c_void_p()
        if self.model:
            self.lib.tinyasr_free(self.model)
            self.model = C.c_void_p()

    def __enter__(self) -> "TinyASR":
        return self

    def __exit__(self, *_: object) -> None:
        self.close()


def _ffmpeg_command(audio_path: Path, max_seconds: int | None = None) -> list[str]:
    command = ["ffmpeg", "-nostdin", "-v", "error"]
    if max_seconds is not None:
        command += ["-t", str(max_seconds)]
    command += [
        "-i",
        str(audio_path),
        "-map",
        "0:a:0",
        "-ac",
        "1",
        "-ar",
        str(SAMPLE_RATE),
        "-f",
        "f32le",
        "pipe:1",
    ]
    return command


def iter_audio(audio_path: Path) -> Iterator[np.ndarray]:
    """Потоково декодирует первую аудиодорожку в mono float32 16 kHz."""
    if shutil.which("ffmpeg") is None:
        raise TinyASRError("FFmpeg не найден. Установите пакет ffmpeg")
    process = subprocess.Popen(
        _ffmpeg_command(audio_path),
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    assert process.stdout is not None
    assert process.stderr is not None
    try:
        while raw := process.stdout.read(CHUNK_SECONDS * SAMPLE_RATE * 4):
            # Отбрасываем только возможный неполный float в конце незавершённого чтения.
            usable = len(raw) - len(raw) % 4
            if usable:
                chunk = np.frombuffer(raw[:usable], dtype="<f4")
                yield np.ascontiguousarray(chunk, dtype=np.float32)
        stderr = process.stderr.read().decode("utf-8", errors="replace").strip()
        return_code = process.wait()
        if return_code != 0:
            raise TinyASRError(f"Ошибка FFmpeg: {stderr or f'код {return_code}'}")
    finally:
        if process.poll() is None:
            process.kill()
            process.wait()


def decode_audio(audio_path: Path, max_seconds: int | None = None) -> np.ndarray:
    chunks = list(iter_audio(audio_path)) if max_seconds is None else _decode_limited(audio_path, max_seconds)
    if not chunks:
        return np.empty(0, dtype=np.float32)
    return np.concatenate(chunks)


def _decode_limited(audio_path: Path, max_seconds: int) -> list[np.ndarray]:
    if shutil.which("ffmpeg") is None:
        raise TinyASRError("FFmpeg не найден. Установите пакет ffmpeg")
    result = subprocess.run(
        _ffmpeg_command(audio_path, max_seconds),
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=False,
    )
    if result.returncode != 0:
        error = result.stderr.decode("utf-8", errors="replace").strip()
        raise TinyASRError(f"Ошибка FFmpeg: {error or result.returncode}")
    return [np.frombuffer(result.stdout, dtype="<f4")]


def words_text(words: list[dict]) -> str:
    """Соединяет слова по правилу TinyASR: join=true означает отсутствие пробела."""
    output = ""
    for item in words:
        raw_text = str(item.get("text", ""))
        text = raw_text if raw_text in ("\n", "\n\n") else raw_text.strip()
        if not text:
            continue
        if not output or item.get("join") or output.endswith("\n"):
            output += text
        else:
            output += " " + text
    return output.strip()


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Локальная транскрибация TinyASR без обращения к сети"
    )
    parser.add_argument("audio", type=Path, help="аудио или видео, поддерживаемое FFmpeg")
    parser.add_argument("--language", "-l", default="auto", help="auto, en, ru или uk (по умолчанию: auto)")
    parser.add_argument("--model", type=Path, default=ROOT / "models/en-ru-uk.tzf", help="путь к .tzf")
    parser.add_argument("--models-dir", type=Path, default=ROOT / "models", help="каталог вспомогательных моделей")
    parser.add_argument("--library", type=Path, default=ROOT / "lib/libtinyasr.so", help="путь к libtinyasr.so")
    parser.add_argument("--threads", type=int, default=min(4, os.cpu_count() or 1), help="потоки CPU (по умолчанию: до 4)")
    parser.add_argument("--beam", type=int, default=4, help="ширина beam search; 1 — быстрее (по умолчанию: 4)")
    parser.add_argument("--no-paragraphs", action="store_true", help="отключить разбивку tinypar")
    parser.add_argument("--json", action="store_true", help="вывести JSON со словами и таймкодами")
    parser.add_argument("--output", "-o", type=Path, help="записать результат в файл вместо stdout")
    parser.add_argument("--title", help="контекст: название чата/контакта")
    parser.add_argument("--description", help="контекст: описание чата/профиля")
    parser.add_argument("--caption", help="контекст: подпись к медиа")
    parser.add_argument("--context-score", type=float, default=1.5, help="сила контекстной подсказки")
    return parser


def main() -> int:
    parser = build_parser()
    args = parser.parse_args()
    if args.threads < 1 or args.beam < 1:
        parser.error("--threads и --beam должны быть положительными")
    if not args.audio.is_file():
        parser.error(f"файл не найден: {args.audio}")

    try:
        with TinyASR(
            model_path=args.model,
            models_dir=args.models_dir,
            library_path=args.library,
            threads=args.threads,
            paragraphs=not args.no_paragraphs,
        ) as recognizer:
            language, probability, words = recognizer.transcribe(
                audio_path=args.audio,
                language=args.language.lower(),
                beam=args.beam,
                title=args.title,
                description=args.description,
                caption=args.caption,
                context_score=args.context_score,
            )
            text = words_text(words)
            if args.json:
                result = {
                    "language": language,
                    "language_probability": probability,
                    "text": text,
                    "words": words,
                }
                output = json.dumps(result, ensure_ascii=False, indent=2)
            else:
                output = text
        if args.output:
            args.output.write_text(output + ("\n" if output else ""), encoding="utf-8")
        else:
            print(output)
        return 0
    except (TinyASRError, OSError) as error:
        print(f"Ошибка: {error}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("Прервано", file=sys.stderr)
        return 130


if __name__ == "__main__":
    raise SystemExit(main())
