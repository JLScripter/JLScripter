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


def extract_source_index(project_root: Path) -> SourceIndex:
    read = lambda relative: (project_root / relative).read_text(
        encoding="utf-8", errors="replace"
    )
    keyword_source = read("src/lexer/keywords.cpp")
    builtin_source = read("src/runtime/builtin.cpp")
    module_source = read("src/modules/module_resolver.cpp")
    error_source = read("src/errors/jerror.cpp")
    keywords = set(
        re.findall(r'\{"([A-Za-z_][A-Za-z0-9_]*)",\s*TokenType::', keyword_source)
    )
    builtins = set(re.findall(r'funcoes\["([^"]+)"\]', builtin_source))
    modules_match = re.search(r"modulosNativos\(\{(.*?)\}\)", module_source, re.DOTALL)
    modules = (
        set(re.findall(r'"([^"]+)"', modules_match.group(1)))
        if modules_match
        else set()
    )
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
