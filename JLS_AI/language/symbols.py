"""Extracao leve de simbolos para contexto, sem substituir o AST oficial."""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from typing import List

COMMENTS_AND_STRINGS = re.compile(
    r"/\*[\s\S]*?\*/|//.*?$|(['\"`])(?:\\.|(?!\1).)*\1", re.MULTILINE
)


@dataclass
class SymbolTable:
    variables: List[str] = field(default_factory=list)
    functions: List[str] = field(default_factory=list)
    imports: List[str] = field(default_factory=list)
    objects: List[str] = field(default_factory=list)


def extract_symbols(code: str) -> SymbolTable:
    stripped = COMMENTS_AND_STRINGS.sub(" ", code)
    variables = re.findall(r"\b(?:va|let|ins|lista|api)\s+([A-Za-z_]\w*)\s*=", stripped)
    functions = re.findall(r"\bfunc\s+([A-Za-z_]\w*)\s*\(", stripped)
    short_functions = re.findall(
        r"(?m)^\s*([A-Za-z_]\w*)\s*\([^\n{}]*\)\s*\{", stripped
    )
    excluded = {
        "if",
        "se",
        "for",
        "para",
        "while",
        "enquanto",
        "switch",
        "escolha",
        "mostrar",
        "return",
        "retorne",
    }
    functions.extend(name for name in short_functions if name not in excluded)
    imports = []
    for declaration in re.finditer(
        r"\bimport\s*(?:\[([^\]]*)\]|(#[A-Za-z_]\w*(?:\s+(?:como|as)\s+[A-Za-z_]\w*)?))",
        stripped,
    ):
        imports.extend(f"#{name}" for name in re.findall(
            r"#([A-Za-z_]\w*)", declaration.group(1) or declaration.group(2)
        ))
    objects = [
        name
        for name in re.findall(r"(?m)^\s*([A-Za-z_]\w*)\s*\{\s*$", stripped)
        if name not in excluded
    ]
    unique = lambda values: list(dict.fromkeys(values))
    return SymbolTable(
        unique(variables), unique(functions), unique(imports), unique(objects)
    )
