"""Fronteira de seguranca para o modo agente."""

from __future__ import annotations

from pathlib import Path


class AuthorizedWorkspace:
    def __init__(self, root: Path):
        self.root = root.resolve()

    def resolve_jls(self, value: str | Path) -> Path:
        candidate = Path(value)
        if not candidate.is_absolute():
            candidate = self.root / candidate
        resolved = candidate.resolve()
        try:
            resolved.relative_to(self.root)
        except ValueError as error:
            raise PermissionError(
                "A JLS AI nao pode acessar arquivos fora do workspace autorizado."
            ) from error
        if resolved.suffix.casefold() != ".jls":
            raise PermissionError("O modo agente aceita somente arquivos .jls.")
        return resolved

    def read(self, value: str | Path) -> str:
        return self.resolve_jls(value).read_text(encoding="utf-8")
