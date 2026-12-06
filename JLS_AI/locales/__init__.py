"""Translation registry for menus, messages, and UI strings.

Loaded lazily so importing this module never reads a missing file.
A consumer calls ``tr(key, language=...)`` and receives the text in the
requested language, falling back to ``pt-BR`` when the key is missing.
"""
from __future__ import annotations

from pathlib import Path
from threading import RLock

_DATA: dict[str, dict[str, str]] = {}
_LOCK = RLock()

_LOCALES_DIR = Path(__file__).resolve().parent

def _ensure_loaded() -> None:
    if _DATA:
        return
    with _LOCK:
        if _DATA:
            return
        for path in sorted(_LOCALES_DIR.glob("*.json")):
            tag = path.stem
            try:
                import json

                document = json.loads(path.read_text(encoding = "utf-8"))
            except (OSError, ValueError):
                continue
            if isinstance(document, dict):
                _DATA[tag] = {str(key): str(value) for key, value in document.items()}

def tr(key: str, *, language: str = "pt-BR", default: str | None = None) -> str:
    """Return the translated string for ``key`` in the requested ``language``.

    When the key is missing, the function falls back to ``pt-BR`` and finally
    to ``default`` so callers always receive a string.
    """
    _ensure_loaded()
    table = _DATA.get(language) or _DATA.get("pt-BR") or{}
    text = table.get(key)
    if text is None and language != "pt-BR":
        text = _DATA.get("pt-BR", {}).get(key)
    if text is None:
        text = default if default is not None else key
    return text

def available() -> list[str]:
    _ensure_loaded()
    return sorted(_DATA.keys())

def reload() -> None:
    with _LOCK:
        _DATA.clear()
        _ensure_loaded()
