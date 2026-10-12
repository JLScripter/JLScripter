"""Fronteira de seguranca para o modo agente."""

from __future__ import annotations

import os
from pathlib import Path

from ..core.settings import ensure_plain_path


class AuthorizedWorkspace:
    def __init__(self, root: Path):
        self.root = root.resolve()

    def resolve_jls(self, value: str | Path) -> Path:
        candidate = Path(value)
        if not candidate.is_absolute():
            candidate = self.root / candidate
        ensure_plain_path(candidate)
        resolved = candidate.resolve()
        try:
            resolved.relative_to(self.root)
        except ValueError as error:
            raise PermissionError(
                "A JLS AI nao pode acessar arquivos fora do workspace autorizado."
            ) from error
        if resolved.suffix.casefold() != ".jls":
            raise PermissionError("O modo agente aceita somente arquivos .jls.")
        for part in resolved.relative_to(self.root).parts:
            name = part.casefold()
            if (
                name in {".git", "node_modules", ".jls", ".jls-cache"}
                or name.startswith((".env", "credentials", "secrets"))
                or name.endswith((".pem", ".key"))
            ):
                raise PermissionError(
                    "Arquivos sensíveis/internos não podem ser lidos pela JLS AI."
                )
        return resolved

    def read(self, value: str | Path) -> str:
        path = self.resolve_jls(value)
        # Read a bounded snapshot. Do not mmap an untrusted/binary/oversized file.
        flags = os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_BINARY", 0)
        descriptor = os.open(path, flags)
        with os.fdopen(descriptor, "rb") as stream:
            content = stream.read(1024 * 1024 + 1)
        if len(content) > 1024 * 1024 or b"\0" in content:
            raise PermissionError(
                "Arquivo binário ou maior que 1 MiB; leitura recusada."
            )
        return content.decode("utf-8-sig")
