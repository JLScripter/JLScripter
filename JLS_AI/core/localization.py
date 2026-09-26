"""Localização de interface sem alterar código JLScript."""

from __future__ import annotations

import json
from pathlib import Path
from typing import Any


class Localizer:
    def __init__(self, directory: Path | None = None):
        root = directory or Path(__file__).resolve().parents[1] / "locales"
        self.catalogs = {
            name: json.loads((root / f"{name}.json").read_text(encoding="utf-8"))
            for name in ("pt-BR", "en-US")
        }

    def text(self, translation_key: str, language: str = "pt-BR", **values: Any) -> str:
        catalog = self.catalogs.get(language, self.catalogs["pt-BR"])
        value: Any = catalog
        for part in translation_key.split("."):
            if not isinstance(value, dict) or part not in value:
                value = self.catalogs["pt-BR"]
                for fallback_part in translation_key.split("."):
                    if not isinstance(value, dict) or fallback_part not in value:
                        return translation_key
                    value = value[fallback_part]
                break
            value = value[part]
        if isinstance(value, str):
            return value.format(**values)
        return str(value)

    def choices(self, key: str, language: str = "pt-BR") -> list[str]:
        catalog = self.catalogs.get(language, self.catalogs["pt-BR"])
        value: Any = catalog
        for part in key.split("."):
            if not isinstance(value, dict) or part not in value:
                return []
            value = value[part]
        return list(value) if isinstance(value, list) else []
