"""Separa linguagem natural de código antes de qualquer classificação semântica."""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from typing import List, Optional


FENCED_CODE = re.compile(r"```(?:jls|jlscript)?\s*\n?(.*?)```", re.I | re.S)
INLINE_CALL = re.compile(r"\b[A-Za-z_]\w*(?:\.[A-Za-z_]\w*)*\s*\([^\n]*?\)")
JL_LINE = re.compile(
    r"^(?:va|let|ins|lista|func|retorne|return|if|se|else|senao|for|para|while|"
    r"enquanto|switch|escolha|case|caso|default|padrao|import(?:a|e)?|"
    r"mostrar|criarApi|api)\b",
    re.I,
)
CODE_PUNCTUATION = re.compile(r"(?:[{}\[\];]|==|!=|<=|>=|\+\+|--|&&|\|\||\w\s*=\s*[^=])")
DIAGNOSTIC = re.compile(r"\bJL\d{3}\b", re.I)


@dataclass(frozen=True)
class CodeDetection:
    raw: str
    natural_text: str
    code_blocks: List[str] = field(default_factory=list)
    signals: List[str] = field(default_factory=list)
    confidence: float = 0.0
    possible_error: Optional[str] = None

    @property
    def has_code(self) -> bool:
        return bool(self.code_blocks)

    @property
    def code(self) -> str:
        return "\n".join(self.code_blocks)


class CodeDetector:
    """Detector conservador: sinais sintáticos fortes ganham de palavras sociais."""

    def detect(self, message: str, pending_code: bool = False) -> CodeDetection:
        blocks: List[str] = []
        signals: set[str] = set()

        def extract_fence(match: re.Match[str]) -> str:
            code = match.group(1).strip()
            if code:
                blocks.append(code)
                signals.update({"CODE", "CODE_BLOCK"})
            return "\n"

        remaining = FENCED_CODE.sub(extract_fence, message)
        natural_lines: List[str] = []
        for line in remaining.splitlines() or [remaining]:
            stripped = line.strip()
            if not stripped:
                continue
            if self._whole_line_code(stripped, pending_code):
                blocks.append(stripped)
                signals.update(self._signals_for(stripped))
                continue

            inline_matches = list(INLINE_CALL.finditer(line))
            if inline_matches:
                cursor = 0
                natural_parts: List[str] = []
                for match in inline_matches:
                    natural_parts.append(line[cursor : match.start()])
                    blocks.append(match.group(0).strip())
                    signals.update(self._signals_for(match.group(0)))
                    cursor = match.end()
                natural_parts.append(line[cursor:])
                natural = " ".join(part.strip() for part in natural_parts if part.strip())
                if natural:
                    natural_lines.append(natural)
                continue
            natural_lines.append(line)

        code = "\n".join(blocks)
        possible_error = self._possible_error(code)
        if possible_error:
            signals.add("POSSIBLE_SYNTAX_ERROR")
        if DIAGNOSTIC.search(message):
            signals.add("DIAGNOSTIC")
        if pending_code:
            signals.add("PENDING_CODE_INPUT")

        confidence = 0.0
        if blocks:
            confidence = 0.98 if {"CODE_BLOCK", "STRING_FRAGMENT"} & signals else 0.90
        return CodeDetection(
            raw=message,
            natural_text="\n".join(natural_lines).strip(),
            code_blocks=blocks,
            signals=sorted(signals),
            confidence=confidence,
            possible_error=possible_error,
        )

    @staticmethod
    def _whole_line_code(text: str, pending_code: bool) -> bool:
        if text[0] in {'"', "'", "`"}:
            return True
        if JL_LINE.search(text) or CODE_PUNCTUATION.search(text):
            return True
        if re.fullmatch(r"[A-Za-z_]\w*(?:\.[A-Za-z_]\w*)*\s*\([^\n]*", text):
            return True
        if pending_code and any(mark in text for mark in ("(", ")", "=", ";", "'", '"', "`")):
            return True
        return False

    @classmethod
    def _signals_for(cls, code: str) -> set[str]:
        signals = {"CODE"}
        stripped = code.strip()
        if stripped.startswith(('"', "'", "`")):
            signals.add("CODE_FRAGMENT")
            signals.add(
                "STRING_LITERAL" if cls._quotes_balanced(stripped) else "STRING_FRAGMENT"
            )
        elif not JL_LINE.search(stripped):
            signals.add("CODE_FRAGMENT")
        return signals

    @classmethod
    def _possible_error(cls, code: str) -> Optional[str]:
        if code and not cls._quotes_balanced(code):
            return "string_nao_finalizada"
        if code.count("{") != code.count("}"):
            return "chaves_desbalanceadas"
        if code.count("[") != code.count("]"):
            return "colchetes_desbalanceados"
        return None

    @staticmethod
    def _quotes_balanced(text: str) -> bool:
        active: Optional[str] = None
        escaped = False
        for char in text:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif active:
                if char == active:
                    active = None
            elif char in {'"', "'", "`"}:
                active = char
        return active is None
