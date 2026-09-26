"""Normalizacao de linguagem natural com protecao de codigo JLScript."""

from __future__ import annotations

import re
import unicodedata
from dataclasses import dataclass
from typing import Dict, List

FENCED_CODE = re.compile(
    r"```(?:jls|jlscript)?\s*\n?(.*?)```", re.IGNORECASE | re.DOTALL
)
STRING_LITERAL = re.compile(r"(['\"`])(?:\\.|(?!\1).)*\1", re.DOTALL)
CODE_HINT = re.compile(
    r"\b(?:va|let|ins|lista|api)\s+[A-Za-z_]\w*\s*=|"
    r"\bfunc(?:\s+[A-Za-z_]\w*)?\s*\(|"
    r"\b(?:if|se|for|para|while|enquanto|switch|escolha)\s*\(|"
    r"\bimport\s*#|"
    r"\bretorne\s+[^?\n]+|"
    r"\b[A-Za-z_]\w*(?:\.[A-Za-z_]\w*)*\s*\([^\n]*\)|"
    r"(?:==|!=|<=|>=|\+\+|--|&&|\|\||\{\s*$)",
    re.IGNORECASE | re.MULTILINE,
)


@dataclass(frozen=True)
class NormalizedMessage:
    raw: str
    natural: str
    normalized: str
    code_blocks: List[str]
    has_code: bool

    @property
    def tokens(self) -> List[str]:
        return re.findall(r"[a-z_][a-z0-9_]*|jl\d{3}", self.normalized)


class Normalizer:
    def __init__(self, abbreviations: Dict[str, str]):
        self.abbreviations = {
            self._fold(key): value for key, value in abbreviations.items()
        }

    @staticmethod
    def _fold(text: str) -> str:
        decomposed = unicodedata.normalize("NFKD", text.casefold())
        return "".join(char for char in decomposed if not unicodedata.combining(char))

    @staticmethod
    def _looks_like_code_line(line: str) -> bool:
        stripped = line.strip()
        if not stripped:
            return False
        if stripped.startswith(("//", "/*", "*", "#")):
            return True
        if re.match(
            r"^(?:va|let|ins|func|retorne|if|se|else|senao|for|para|while|enquanto|switch|escolha|case|caso|default|padrao|import|mostrar|criarApi)\b",
            stripped,
            re.I,
        ):
            return True
        return bool(
            re.match(r"^[A-Za-z_]\w*(?:\.[A-Za-z_]\w*)*\s*\([^\n]*\)\s*;?$", stripped)
        )

    def normalize(self, message: str) -> NormalizedMessage:
        code_blocks: List[str] = []

        def fenced(match: re.Match[str]) -> str:
            code_blocks.append(match.group(1).strip())
            return "\n"

        without_fences = FENCED_CODE.sub(fenced, message)
        natural_lines: List[str] = []
        for line in without_fences.splitlines() or [without_fences]:
            if self._looks_like_code_line(line):
                code_blocks.append(line.strip())
            else:
                natural_lines.append(line)

        natural = "\n".join(natural_lines).strip()
        masked = STRING_LITERAL.sub(" ", natural)
        folded = self._fold(masked)
        words = re.findall(r"\b[\w]+\b|[^\w\s]", folded, re.UNICODE)
        expanded = [
            (
                self._fold(self.abbreviations.get(word, word))
                if re.match(r"^\w+$", word)
                else word
            )
            for word in words
        ]
        normalized = " ".join(expanded)
        normalized = re.sub(r"\s+([?!.,:;])", r"\1", normalized)
        normalized = re.sub(r"\s+", " ", normalized).strip()
        has_code = bool(code_blocks or CODE_HINT.search(without_fences))
        return NormalizedMessage(message, natural, normalized, code_blocks, has_code)
