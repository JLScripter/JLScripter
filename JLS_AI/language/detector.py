"""Detect the most likely target language for the user's request.

The detector combines:
* File extension when a path is present.
* Heuristic pattern scoring over the prompt content.
* Explicit ``jls/...`` overrides emitted by the JLShell.

The result is one of: ``jls``, ``javascript``, ``typescript``, ``python``,
``cpp``, ``html``, ``css`` or ``jsx``. ``auto`` means no reliable signal.
"""
from __future__ import annotations

import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable

_LANGUAGE_ORDER = (
    "jls",
    "javascript",
    "typescript",
    "python",
    "cpp",
    "html",
    "css",
    "jsx",
)

_EXTENSIONS: dict[str, tuple[str, ...]] = {
    "jls":(".jls",),
    "javascript":(".js", ".mjs", ".cjs"),
    "typescript":(".ts", ".mts", ".cts", ".d.ts"),
    "python":(".py", ".pyw", ".pyi"),
    "cpp":(".cpp", ".cc", ".cxx", ".hpp", ".hh", ".h", ".ipp"),
    "html":(".html", ".htm"),
    "css":(".css",),
    "jsx":(".jsx", ".tsx"),
}

_KEYWORDS: dict[str, tuple[str, ...]] = {
    "jls":(
        "jlscript",
        "jl script",
        "importar #",
        "mostrar",
        "retorne",
        "func ",
    ),
    "javascript":(
        "javascript",
        "node.js",
        "nodejs",
        "const ",
        "let ",
        "function ",
        "=>",
        ".then(",
    ),
    "typescript":(
        "typescript",
        "type ",
        "interface ",
        ": string",
        ": number",
        ": boolean",
        "tsc",
    ),
    "python":(
        "python",
        "py ",
        "def ",
        "import ",
        "print(",
        "self.",
        "pip ",
        "venv",
    ),
    "cpp":(
        "c++",
        "cpp",
        "#include",
        "std::",
        "namespace ",
        "constexpr",
        "template<",
        "int main(",
    ),
    "html":(
        "html",
        "<!doctype html",
        "<div",
        "<span",
        "<section",
        "<head>",
    ),
    "css":(
        "css",
        "flexbox",
        "grid-template",
        "@media",
        ":root",
        "var(--",
    ),
    "jsx":(
        "jsx",
        "tsx",
        "react",
        "usestate",
        "useeffect",
        "component",
    ),
}

@dataclass
class DetectionResult:
    language: str = "auto"
    confidence: float = 0.0
    scores: dict[str, float] = field(default_factory = dict)
    reason: str = ""

    def __bool__(self) -> bool:
        return self.language != "auto" and self.confidence > 0

def _scores(text: str) -> dict[str, float]:
    lowered = text.casefold()
    result: dict[str, float] = {}
    for language, keywords in _KEYWORDS.items():
        score = 0.0
        for keyword in keywords:
            if keyword in lowered:
                score += 1.0
                if len(keyword) >= 5:
                    score += 0.4
        result[language] = score
    return result

def _extension_languages(path: Path | str) -> list[str]:
    suffix = Path(path).suffix.casefold() if path else ""
    if not suffix:
        return[]
    matches: list[str] = []
    for language, extensions in _EXTENSIONS.items():
        if suffix in extensions:
            matches.append(language)
    return matches

def _explicit_override(text: str) -> str | None:
    match = re.search(r"\bjls[\s_-]*([a-z+\-]+)\b", text, re.IGNORECASE)
    if not match:
        return None
    candidate = match.group(1).casefold()
    for language in _LANGUAGE_ORDER:
        if language == candidate:
            return language
        for alias in _EXTENSIONS.get(language, ()):
            if alias.lstrip(".").casefold() == candidate:
                return language
    return None

def detect(text: str, *, filename: str | None = None) -> DetectionResult:
    """Return the most likely language for the user's request."""
    if not text and not filename:
        return DetectionResult(reason = "no input")
    if re.search(r"\b(?:jlscript|jl script)\b", text or "", re.I) and not re.search(r"\b(?:javascript|typescript|python|cpp|html|css|jsx|react|c\+\+)\b", text or "", re.I):
        return DetectionResult("jls", 1.0, {"jls": 1.0}, "explicit-name")
    if filename:
        candidates = _extension_languages(filename)
        if candidates:
            language = candidates[0]
            return DetectionResult(
                language = language,
                confidence = 0.95,
                scores = {language: 0.95},
                reason = "extension:" + language,
            )
    scores = _scores(text or "")
    explicit = _explicit_override(text or "")
    if explicit:
        scores[explicit] = max(scores.get(explicit, 0.0), 3.0)
    winner = max(scores.items(), key = lambda item: item[1], default = ("auto", 0.0))
    language, score = winner
    if score <= 0.0:
        return DetectionResult(reason = "no match")
    return DetectionResult(
        language = language,
        confidence = min(1.0, score / 4.0),
        scores = scores,
        reason = "explicit" if explicit else "keywords",
    )

def iter_languages() -> Iterable[str]:
    return _LANGUAGE_ORDER

def is_jlscript(language: str) -> bool:
    return language == "jls"
