"""Converte uma sequencia de objetos JSON em JSONL canonico (um objeto por linha)."""

from __future__ import annotations

import json
import sys
from pathlib import Path


def format_file(path: Path) -> int:
    raw = path.read_text(encoding="utf-8")
    decoder = json.JSONDecoder()
    cursor = 0
    objects = []
    while cursor < len(raw):
        while cursor < len(raw) and raw[cursor].isspace():
            cursor += 1
        if cursor >= len(raw):
            break
        value, cursor = decoder.raw_decode(raw, cursor)
        if not isinstance(value, dict):
            raise ValueError(f"{path}: cada entrada JSONL precisa ser um objeto")
        objects.append(value)
    canonical = "\n".join(json.dumps(value, ensure_ascii=False, separators=(",", ":")) for value in objects) + "\n"
    path.write_text(canonical, encoding="utf-8")
    return len(objects)


def main(argv: list[str]) -> int:
    if not argv:
        base = Path(__file__).resolve().parents[1] / "data"
        paths = [base / "knowledge.jsonl", base / "examples.jsonl", base / "rules.jsonl"]
    else:
        paths = [Path(value) for value in argv]
    for path in paths:
        print(f"{path}: {format_file(path)} entradas")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
