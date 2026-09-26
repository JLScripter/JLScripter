"""Contrato de diagnostico recebido do Problems/compilador oficial."""

from __future__ import annotations

import re
from dataclasses import dataclass
from typing import Any, Dict


@dataclass(frozen=True)
class Diagnostic:
    file: str
    code: str
    line: int
    column: int
    length: int
    message: str

    @classmethod
    def from_dict(cls, value: Dict[str, Any]) -> "Diagnostic":
        code = str(value.get("code", "")).upper()
        if not re.fullmatch(r"JL\d{3}", code):
            raise ValueError("Diagnostico precisa conter um codigo JLxxx.")
        return cls(
            file=str(value.get("file", "")),
            code=code,
            line=max(1, int(value.get("line", 1))),
            column=max(1, int(value.get("column", 1))),
            length=max(1, int(value.get("length", 1))),
            message=str(value.get("message", "")),
        )
