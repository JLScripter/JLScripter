"""Coordenador read-only do modo agente inicial."""

from __future__ import annotations

from pathlib import Path
from typing import Optional

from .fixer import FixResult, Fixer
from .workspace import AuthorizedWorkspace
from ..language.analyzer import AnalysisResult, JLSAnalyzer


class JLSAgent:
    def __init__(
        self,
        workspace_root: Path,
        analyzer: Optional[JLSAnalyzer] = None,
        fixer: Optional[Fixer] = None,
    ):
        self.workspace = AuthorizedWorkspace(workspace_root)
        self.analyzer = analyzer or JLSAnalyzer()
        self.fixer = fixer

    def analyze(self, file: str | Path) -> AnalysisResult:
        allowed = self.workspace.resolve_jls(file)
        return self.analyzer.analyze_file(allowed, self.workspace.root)

    def propose_fix(
        self, file: str | Path, diagnostic_code: Optional[str]
    ) -> Optional[FixResult]:
        if not self.fixer:
            return None
        code = self.workspace.read(file)
        return self.fixer.propose(code, diagnostic_code)

    def apply_fix(self, *_: object) -> None:
        raise PermissionError(
            "A primeira versao da JLS AI nao altera arquivos; ela apenas propoe correcoes."
        )
