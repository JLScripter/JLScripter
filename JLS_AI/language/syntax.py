"""Consultas de sintaxe sobre o catalogo extraido do lexer/parser."""

from __future__ import annotations

from typing import Any, Dict, Iterable, Optional


class SyntaxCatalog:
    def __init__(self, document: Dict[str, Any]):
        self.document = document
        self.keywords = {entry["lexeme"]: entry for entry in document.get("keywords", [])}
        self.constructs = {entry["id"]: entry for entry in document.get("constructs", [])}

    def keyword(self, lexeme: str) -> Optional[Dict[str, Any]]:
        return self.keywords.get(lexeme)

    def aliases(self, construct: str) -> Iterable[str]:
        entry = self.constructs.get(construct, {})
        return entry.get("aliases", [])
