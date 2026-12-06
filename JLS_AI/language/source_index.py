"""Auditoria de deriva entre os dados curados e o fonte C++ real."""

from __future__ import annotations

import re
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Set


@dataclass
class SourceIndex:
    keywords: Set[str]
    builtins: Set[str]
    modules: Set[str]
    error_codes: Set[str]


def _official_modules(source: str) -> Set[str]:
    """Read the current factory table and registrar calls, not the resolver."""
    tokens = re.findall(
        r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"|'
        r"'(?:\\.|[^'\\])*'|[A-Za-z_]\w*|[^\s]",
        source,
    )
    tokens = [token for token in tokens if not token.startswith(("//", "/*"))]
    factories = {
        tokens[index + 1][1:-1]
        for index in range(len(tokens) - 7)
        if tokens[index] == "{"
        and tokens[index + 1].startswith('"')
        and tokens[index + 2] == ","
        and tokens[index + 4 : index + 8] == [":", ":", "criar", "}"]
    }
    modules: Set[str] = set()
    closing = {")": "(", "]": "[", "}": "{"}
    for index, token in enumerate(tokens[:-1]):
        if token != "registrar" or tokens[index + 1] != "(":
            continue
        arguments: List[List[str]] = []
        stack = ["("]
        start = index + 2
        for cursor in range(start, len(tokens)):
            current = tokens[cursor]
            if current in ("(", "[", "{"):
                stack.append(current)
            elif current in closing:
                if not stack or stack.pop() != closing[current]:
                    break
                if not stack:
                    arguments.append(tokens[start:cursor])
                    break
            elif current == "," and len(stack) == 1:
                arguments.append(tokens[start:cursor])
                start = cursor + 1
        if len(arguments) < 3 or (len(arguments) > 3 and arguments[3] == ["false"]):
            continue
        name = arguments[0]
        if len(name) == 1 and name[0].startswith('"'):
            modules.add(name[0][1:-1])
            modules.update(
                value[1:-1] for value in arguments[1] if value.startswith('"')
            )
        elif name == ["entry", ".", "first"]:
            modules.update(factories)
    return modules


def extract_source_index(project_root: Path) -> SourceIndex:
    read = lambda relative: (project_root / relative).read_text(
        encoding="utf-8", errors="replace"
    )
    keyword_source = read("src/frontend/lexer/keywords.cpp")
    builtin_source = read("src/runtime/core/builtin.cpp")
    module_source = read("src/runtime/modules/official_modules.cpp")
    error_source = read("src/diagnostics/jerror.cpp")
    keywords = set(
        re.findall(r'\{"([A-Za-z_][A-Za-z0-9_]*)",\s*TokenType::', keyword_source)
    )
    builtins = set(re.findall(r'funcoes\["([^"]+)"\]', builtin_source))
    modules = _official_modules(module_source)
    error_codes = set(re.findall(r'return\s+"(JL\d{3})"', error_source))
    return SourceIndex(keywords, builtins, modules, error_codes)


def audit_data(project_root: Path, documents: Dict[str, object]) -> List[str]:
    index = extract_source_index(project_root)
    issues: List[str] = []
    data_keywords = {entry["lexeme"] for entry in documents["syntax.json"]["keywords"]}
    data_builtins = {entry["name"] for entry in documents["builtins.json"]["functions"]}
    data_modules = {
        name
        for entry in documents["libraries.json"]["libraries"]
        for name in entry.get("resolver_names", [])
    }
    module_owners: Dict[str, List[str]] = {}
    for entry in documents["libraries.json"]["libraries"]:
        library_id = str(entry.get("id", ""))
        resolver_names = entry.get("resolver_names", [])
        if not resolver_names:
            issues.append(f"modules: catalogo sem resolver_names: {library_id}")
        for name in resolver_names:
            module_owners.setdefault(str(name), []).append(library_id)
            if library_id != name:
                issues.append(
                    f"modules: catalogo de #{name} agrupado incorretamente em {library_id}"
                )
    for name, owners in module_owners.items():
        if len(owners) != 1:
            issues.append(f"modules: #{name} possui {len(owners)} entradas no catalogo")
    data_errors = {
        entry["code"]
        for entry in documents["errors.json"]["errors"]
        if entry.get("origin") == "jerror"
    }
    for label, source_set, data_set in (
        ("keywords", index.keywords, data_keywords),
        ("builtins", index.builtins, data_builtins),
        ("modules", index.modules, data_modules),
        ("errors", index.error_codes, data_errors),
    ):
        missing = sorted(source_set - data_set)
        extra = sorted(data_set - source_set)
        if missing:
            issues.append(f"{label}: ausentes nos dados: {', '.join(missing)}")
        if extra:
            issues.append(f"{label}: nao encontrados no fonte: {', '.join(extra)}")
    return issues
