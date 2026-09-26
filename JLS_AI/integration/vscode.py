"""Estado incremental e debounce para eventos futuros da extensao VS Code."""

from __future__ import annotations

import hashlib
import time
from dataclasses import dataclass
from typing import Any, Dict, Optional

from ..agent.diagnostics import Diagnostic
from ..core.context import AIContext

EVENT_TYPES = {
    "arquivo_aberto",
    "arquivo_alterado",
    "arquivo_salvo",
    "cursor_alterado",
    "diagnostico_adicionado",
    "diagnostico_removido",
}


@dataclass
class EventResult:
    accepted: bool
    analyze_now: bool
    reason: str


class VSCodeBridge:
    def __init__(self, context: Optional[AIContext] = None, debounce_ms: int = 350):
        self.context = context or AIContext()
        self.debounce_ms = debounce_ms
        self._last_change_ms = 0.0
        self._last_hash = ""

    def handle(
        self, event: Dict[str, Any], now_ms: Optional[float] = None
    ) -> EventResult:
        kind = str(event.get("type", ""))
        if kind not in EVENT_TYPES:
            return EventResult(False, False, "evento_desconhecido")
        now = now_ms if now_ms is not None else time.monotonic() * 1000
        if event.get("file"):
            self.context.arquivo = str(event["file"])
        diagnostic_data = event.get("diagnostic", event)
        self.context.add_event(
            {
                "timestamp": event.get("timestamp", now),
                "type": kind,
                "file": event.get("file", self.context.arquivo),
                "code": diagnostic_data.get("code") if isinstance(diagnostic_data, dict) else None,
            }
        )

        if kind in {"arquivo_aberto", "arquivo_salvo"}:
            self.context.conteudo = event.get("content", self.context.conteudo)
            return EventResult(True, True, kind)
        if kind == "arquivo_alterado":
            content = str(event.get("content", ""))
            digest = hashlib.sha1(content.encode("utf-8", "replace")).hexdigest()
            if digest == self._last_hash:
                return EventResult(True, False, "conteudo_inalterado")
            elapsed = now - self._last_change_ms
            self._last_change_ms, self._last_hash = now, digest
            self.context.conteudo = content
            self.context.ultima_alteracao = str(event.get("timestamp", "")) or None
            return EventResult(
                True,
                elapsed >= self.debounce_ms,
                (
                    "debounce_liberado"
                    if elapsed >= self.debounce_ms
                    else "debounce_aguardando"
                ),
            )
        if kind == "cursor_alterado":
            self.context.cursor = {
                "line": int(event.get("line", 1)),
                "column": int(event.get("column", 1)),
            }
            self.context.linha = self.context.cursor["line"]
            return EventResult(True, False, kind)
        if kind == "diagnostico_adicionado":
            diagnostic = Diagnostic.from_dict(event.get("diagnostic", event))
            self.context.diagnosticos.append(diagnostic.__dict__)
            return EventResult(True, True, kind)
        code = str(event.get("code", "")).upper()
        self.context.diagnosticos = [
            item
            for item in self.context.diagnosticos
            if str(item.get("code", "")).upper() != code
        ]
        return EventResult(True, False, kind)
