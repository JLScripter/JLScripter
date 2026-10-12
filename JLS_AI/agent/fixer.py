"""Correcoes pequenas, propostas em memoria e sempre acompanhadas de confianca."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Any, Dict, Optional


@dataclass(frozen=True)
class FixResult:
    corrected_code: Optional[str]
    description: str
    confidence: float
    confidence_level: str
    safe: bool
    source: str


class Fixer:
    def __init__(self, errors_document: Dict[str, Any]):
        self.errors = {item["code"]: item for item in errors_document.get("errors", [])}

    def propose(self, code: str, diagnostic_code: Optional[str]) -> Optional[FixResult]:
        if not code.strip():
            return None
        if diagnostic_code in (None, "JL003"):
            corrected = self._close_unterminated_string(code)
            if corrected and corrected != code:
                return FixResult(
                    corrected,
                    "Fechei a aspa aberta antes do delimitador final da chamada.",
                    0.96,
                    "alta",
                    True,
                    "src/frontend/lexer/literals.cpp",
                )
            if code.count("{") == code.count("}") + 1:
                return FixResult(
                    code.rstrip() + "\n}",
                    "Adicionei a única chave de fechamento ausente no fim do trecho.",
                    0.86,
                    "alta",
                    True,
                    "src/frontend/parser/statements.cpp",
                )
        return None

    @staticmethod
    def _close_unterminated_string(code: str) -> Optional[str]:
        lines = code.splitlines()
        changed = False
        result = []
        for line in lines:
            updated = line
            for quote in ("'", '"', "`"):
                count = 0
                escaped = False
                opening = -1
                for char in line:
                    if escaped:
                        escaped = False
                    elif char == "\\":
                        escaped = True
                    elif char == quote:
                        count += 1
                        if count % 2 == 1:
                            opening = line.find(quote, opening + 1)
                if count % 2 == 1:
                    candidates = [
                        position
                        for delimiter in (")", "]", "}", ";")
                        for position in [line.find(delimiter, opening + 1)]
                        if position >= 0
                    ]
                    position = min(candidates) if candidates else len(line)
                    updated = line[:position] + quote + line[position:]
                    changed = True
                    break
            result.append(updated)
        return "\n".join(result) if changed else None
