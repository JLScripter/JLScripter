"""Analise de contexto e ponte read-only para ``jls lint``."""

from __future__ import annotations

import os
import re
import shutil
import subprocess
from dataclasses import dataclass, field
from pathlib import Path
from typing import List, Optional

from .symbols import SymbolTable, extract_symbols


@dataclass
class AnalysisResult:
    has_code: bool
    symbols: SymbolTable = field(default_factory=SymbolTable)
    diagnostics: List[str] = field(default_factory=list)
    official_validation: Optional[bool] = None
    validator_output: str = ""
    source: str = "lightweight-context"


class JLSAnalyzer:
    CODE_PATTERN = re.compile(
        r"\b(?:va|let|ins|lista|func|retorne|return|if|se|for|para|while|enquanto|switch|escolha|import(?:a|e)?|mostrar|criarApi)\b|"
        r"\b[A-Za-z_]\w*\s*\([^\n]*\)|(?:==|!=|<=|>=|\+\+|--|&&|\|\|)",
        re.IGNORECASE,
    )

    def __init__(self, executable: Optional[Path] = None):
        self.executable = executable

    def analyze_code(self, code: str) -> AnalysisResult:
        has_code = bool(self.CODE_PATTERN.search(code) or "```jls" in code.casefold())
        diagnostics: List[str] = []
        if code.count("{") != code.count("}"):
            diagnostics.append(
                "Possivel desbalanceamento de chaves; confirme com jls lint."
            )
        if code.count("[") != code.count("]"):
            diagnostics.append(
                "Possivel desbalanceamento de colchetes; confirme com jls lint."
            )
        return AnalysisResult(has_code, extract_symbols(code), diagnostics)

    def analyze_file(
        self, file: Path, workspace_root: Optional[Path] = None
    ) -> AnalysisResult:
        resolved = file.resolve()
        if resolved.suffix.casefold() != ".jls":
            raise ValueError("A JLS AI analisa somente arquivos .jls.")
        if workspace_root:
            root = workspace_root.resolve()
            try:
                resolved.relative_to(root)
            except ValueError as error:
                raise PermissionError(
                    "Arquivo fora do workspace autorizado."
                ) from error
        code = resolved.read_text(encoding="utf-8")
        result = self.analyze_code(code)
        executable = self._find_executable(resolved)
        if not executable:
            result.diagnostics.append(
                "jls nao foi localizado; analise oficial nao executada."
            )
            return result
        process = subprocess.run(
            [str(executable), "--no-color", "lint", str(resolved)],
            cwd=str(resolved.parent),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=10,
            check=False,
        )
        output = (process.stdout + process.stderr).strip()
        result.official_validation = process.returncode == 0
        result.validator_output = output
        result.source = "jls lint"
        if process.returncode != 0 and output:
            result.diagnostics.append(output)
        return result

    def _find_executable(self, near: Path) -> Optional[Path]:
        if self.executable and self.executable.is_file():
            return self.executable
        configured = os.environ.get("JLS_EXECUTABLE")
        if configured and Path(configured).is_file():
            return Path(configured)
        for parent in (near.parent, *near.parents):
            filename = "jls.exe" if os.name == "nt" else "jls"
            # Layout local/instalado atual; mantenha a raiz como fallback legado.
            for candidate in (parent / "bin" / filename, parent / filename):
                if candidate.is_file():
                    return candidate
        located = shutil.which("jls")
        return Path(located) if located else None
