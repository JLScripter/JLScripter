"""Catalogo fiel aos identificadores de ``src/diagnostics/jerror.cpp``."""

from __future__ import annotations

from typing import Any, Dict, Optional


class ErrorKnowledge:
    def __init__(self, document: Dict[str, Any]):
        self.index = {item["code"].upper(): item for item in document.get("errors", [])}

    def find(self, code: str) -> Optional[Dict[str, Any]]:
        return self.index.get(code.upper())

    def explain(self, code: str) -> Optional[str]:
        item = self.find(code)
        if not item:
            return None
        return f"{item['code']} — {item['title']}\n\n{item['explanation']}\n\nSugestão: {item['suggestion']}"
