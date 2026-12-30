#!/usr/bin/env python3
"""Create a language-subset TZF model without changing its quantized weights.

This applies the same row removal as TinyASR's upstream DROP_LANGS exporter:
language embedding rows, per-language token blocks in vocabulary-sized tensors,
and tokenizer pieces are removed together. Only Python's standard library is used.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import struct
from collections import OrderedDict
from pathlib import Path


class Reader:
    def __init__(self, data: bytes):
        self.data = data
        self.pos = 0

    def take(self, size: int) -> bytes:
        end = self.pos + size
        if size < 0 or end > len(self.data):
            raise ValueError("Unexpected end of TZF file")
        result = self.data[self.pos:end]
        self.pos = end
        return result

    def unpack(self, fmt: str):
        size = struct.calcsize(fmt)
        values = struct.unpack(fmt, self.take(size))
        return values[0] if len(values) == 1 else values

    def string(self) -> str:
        size = self.unpack("<H")
        return self.take(size).decode("utf-8")

    def align4(self) -> None:
        self.take(-self.pos % 4)


def product(values: list[int]) -> int:
    return math.prod(values) if values else 1


def read_model(path: Path) -> dict:
    reader = Reader(path.read_bytes())
    magic = reader.take(4)
    if magic not in {b"TZF3", b"TZF4", b"TZF5", b"TZF6", b"TZF7"}:
        raise ValueError(f"Unsupported model format {magic!r}; expected TZF3-TZF7")

    config = OrderedDict()
    for _ in range(reader.unpack("<I")):
        key = reader.string()
        config[key] = reader.unpack("<i")
    text = OrderedDict()
    for _ in range(reader.unpack("<I")):
        key = reader.string()
        text[key] = reader.string()

    tensors = []
    for _ in range(reader.unpack("<I")):
        name = reader.string()
        integer = reader.unpack("<B")
        if integer not in (0, 1):
            raise ValueError(f"Unsupported tensor kind {integer} in {name}")
        ndim = reader.unpack("<B")
        dims_value = reader.unpack(f"<{ndim}I")
        dims = [dims_value] if ndim == 1 else list(dims_value)
        count = product(dims)
        tensor = {"name": name, "integer": integer, "dims": dims}
        if not integer:
            reader.align4()
            tensor["raw"] = reader.take(count * 4)
        else:
            bits, group, scale_type = reader.unpack("<BIB")
            if not dims or not dims[0] or not group or bits not in (4, 8):
                raise ValueError(f"Invalid quantized tensor header in {name}")
            rows = dims[0]
            row = math.ceil((count / rows) / group) * group
            total = rows * row
            raw_size = total if bits == 8 else (total + 1) // 2
            reader.align4()
            tensor.update(bits=bits, group=group, scale_type=scale_type, row=row)
            tensor["raw"] = reader.take(raw_size)
            reader.align4()
            scale_size = (total // group) * (2 if scale_type == 1 else 4)
            tensor["scales"] = reader.take(scale_size)
        tensors.append(tensor)

    pieces = [reader.string() for _ in range(reader.unpack("<I"))]
    if reader.pos != len(reader.data):
        raise ValueError(f"Unexpected trailing data at byte {reader.pos}")
    return {"magic": magic, "config": config, "text": text, "tensors": tensors, "pieces": pieces}


def write_string(output: bytearray, value: str) -> None:
    encoded = value.encode("utf-8")
    output += struct.pack("<H", len(encoded)) + encoded


def align4(output: bytearray) -> None:
    output += b"\0" * (-len(output) % 4)


def subset_tensor(tensor: dict, rows: list[int]) -> dict:
    result = dict(tensor)
    dims = tensor["dims"]
    result["dims"] = [len(rows)] + dims[1:]
    if not tensor["integer"]:
        row_size = product(dims[1:]) * 4
        result["raw"] = b"".join(tensor["raw"][row * row_size:(row + 1) * row_size] for row in rows)
        return result

    padded_row = tensor["row"]
    if tensor["bits"] == 4 and padded_row % 2:
        raise ValueError(f"Cannot split odd-sized INT4 rows in {tensor['name']}")
    raw_row_size = padded_row if tensor["bits"] == 8 else padded_row // 2
    result["raw"] = b"".join(
        tensor["raw"][row * raw_row_size:(row + 1) * raw_row_size] for row in rows
    )
    scale_row_size = padded_row // tensor["group"]
    scale_bytes = 2 if tensor["scale_type"] == 1 else 4
    scale_row_size *= scale_bytes
    result["scales"] = b"".join(
        tensor["scales"][row * scale_row_size:(row + 1) * scale_row_size] for row in rows
    )
    return result


def reindex_language_settings(settings: OrderedDict, old_indices: list[int]) -> OrderedDict:
    pattern = re.compile(r"^lang\.(\d+)(?=\.|$)")
    unchanged = OrderedDict((key, value) for key, value in settings.items() if not pattern.match(key))
    for new_index, old_index in enumerate(old_indices):
        prefix = f"lang.{old_index}"
        for key, value in settings.items():
            if key == prefix or key.startswith(prefix + "."):
                unchanged[f"lang.{new_index}" + key[len(prefix):]] = value
    return unchanged


def subset_model(model: dict, languages: list[str]) -> dict:
    config = model["config"]
    text = model["text"]
    old_count = int(config["n_langs"])
    shared = int(config["shared"])
    language_size = int(config["lang_size"])
    old_vocab = shared + old_count * language_size
    original_languages = [text.get(f"lang.{index}") for index in range(old_count)]
    if any(not language for language in original_languages):
        raise ValueError("Model does not contain a complete TZF3 language table")
    if len(set(languages)) != len(languages) or any(language not in original_languages for language in languages):
        raise ValueError(f"Requested languages {languages} are not a unique subset of {original_languages}")

    old_indices = [original_languages.index(language) for language in languages]
    token_rows = list(range(shared)) + [
        shared + language_index * language_size + offset
        for language_index in old_indices
        for offset in range(language_size)
    ]
    if len(model["pieces"]) < old_vocab:
        raise ValueError("Tokenizer is shorter than the model vocabulary")

    result = dict(model)
    result["config"] = reindex_language_settings(config, old_indices)
    result["config"]["n_langs"] = len(languages)
    result["config"]["vocab"] = len(token_rows)
    result["text"] = reindex_language_settings(text, old_indices)
    result["pieces"] = [model["pieces"][index] for index in token_rows] + model["pieces"][old_vocab:]

    tensors = []
    for tensor in model["tensors"]:
        dims = tensor["dims"]
        if tensor["name"] in {"lang_embed.weight", "lang_dec.weight"} and dims and dims[0] == old_count:
            tensor = subset_tensor(tensor, old_indices)
        elif dims and dims[0] == old_vocab:
            tensor = subset_tensor(tensor, token_rows)
        tensors.append(tensor)
    result["tensors"] = tensors
    result["languages"] = languages
    return result


def write_model(model: dict, path: Path) -> None:
    output = bytearray(model["magic"])
    output += struct.pack("<I", len(model["config"]))
    for key, value in model["config"].items():
        write_string(output, key)
        output += struct.pack("<i", value)
    output += struct.pack("<I", len(model["text"]))
    for key, value in model["text"].items():
        write_string(output, key)
        write_string(output, value)

    output += struct.pack("<I", len(model["tensors"]))
    for tensor in model["tensors"]:
        write_string(output, tensor["name"])
        output += struct.pack("<BB", tensor["integer"], len(tensor["dims"]))
        output += struct.pack(f"<{len(tensor['dims'])}I", *tensor["dims"])
        if tensor["integer"]:
            output += struct.pack("<BIB", tensor["bits"], tensor["group"], tensor["scale_type"])
        align4(output)
        output += tensor["raw"]
        if tensor["integer"]:
            align4(output)
            output += tensor["scales"]

    output += struct.pack("<I", len(model["pieces"]))
    for piece in model["pieces"]:
        write_string(output, piece)

    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.parent.mkdir(parents=True, exist_ok=True)
    temporary.write_bytes(output)
    temporary.replace(path)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--languages", default="en,ru", help="Comma-separated language codes to keep")
    args = parser.parse_args()
    languages = [value.strip() for value in args.languages.split(",") if value.strip()]
    if not languages:
        parser.error("At least one language is required")

    model = read_model(args.input)
    result = subset_model(model, languages)
    write_model(result, args.output)
    verified = read_model(args.output)
    actual_languages = [verified["text"][f"lang.{index}"] for index in range(verified["config"]["n_langs"])]
    if actual_languages != languages:
        raise ValueError(f"Output language verification failed: {actual_languages}")
    digest = hashlib.sha256(args.output.read_bytes()).hexdigest()
    print(json.dumps({
        "output": str(args.output),
        "languages": actual_languages,
        "bytes": args.output.stat().st_size,
        "sha256": digest,
    }, ensure_ascii=False))


if __name__ == "__main__":
    main()
