"""Contexto de editor e memoria curta, sem banco de historico."""

from __future__ import annotations

import hashlib
import json
import os
import tempfile
from collections import deque
from dataclasses import asdict, dataclass, field
from pathlib import Path
from typing import Any, Deque, Dict, List, Optional


@dataclass
class AIContext:
    arquivo: Optional[str] = None
    conteudo: Optional[str] = None
    linha: Optional[int] = None
    cursor: Optional[Dict[str, int]] = None
    funcao: Optional[str] = None
    variaveis: List[str] = field(default_factory=list)
    imports: List[str] = field(default_factory=list)
    diagnosticos: List[Dict[str, Any]] = field(default_factory=list)
    ultima_alteracao: Optional[str] = None
    ultima_intencao: Optional[str] = None
    ultimo_assunto: Optional[str] = None
    modo: str = "normal"
    estado_tarefa: str = "IDLE"
    tarefa_atual: Optional[str] = None
    acao_pendente: Optional[str] = None
    entrada_esperada: Optional[str] = None
    codigo_atual: Optional[str] = None
    erro_atual: Optional[str] = None
    subtopico_atual: Optional[str] = None
    mensagens_incompativeis: int = 0
    idade_contexto: int = 0
    exemplos_usados: List[str] = field(default_factory=list)
    respostas_recentes: List[str] = field(default_factory=list)
    aberturas_recentes: List[str] = field(default_factory=list)
    exemplos_recentes: List[str] = field(default_factory=list)
    idioma_resposta: str = "pt-BR"
    atos_conversa_recentes: List[str] = field(default_factory=list)
    entidades: Dict[str, str] = field(default_factory=dict)
    pilha_contexto: List[Dict[str, Any]] = field(default_factory=list)
    resumo_conversa: Optional[str] = None
    eventos: List[Dict[str, Any]] = field(default_factory=list)

    def update(self, values: Optional[Dict[str, Any]]) -> None:
        if not values:
            return
        aliases = {
            "file": "arquivo",
            "content": "conteudo",
            "line": "linha",
            "diagnostics": "diagnosticos",
            "current_file": "arquivo",
            "current_code": "codigo_atual",
            "current_error": "erro_atual",
            "current_topic": "ultimo_assunto",
            "pending_action": "acao_pendente",
            "expected_input": "entrada_esperada",
        }
        for key, value in values.items():
            target = aliases.get(key, key)
            if hasattr(self, target) and value is not None:
                setattr(self, target, value)

    def to_dict(self) -> Dict[str, Any]:
        return asdict(self)

    def clear_conversation(self) -> None:
        self.ultima_intencao = None
        self.ultimo_assunto = None
        self.subtopico_atual = None
        self.estado_tarefa = "IDLE"
        self.tarefa_atual = None
        self.acao_pendente = None
        self.entrada_esperada = None
        self.mensagens_incompativeis = 0
        self.idade_contexto = 0
        self.exemplos_usados.clear()
        self.respostas_recentes.clear()
        self.aberturas_recentes.clear()
        self.exemplos_recentes.clear()
        self.atos_conversa_recentes.clear()
        self.entidades.clear()
        self.pilha_contexto.clear()
        self.resumo_conversa = None

    def add_event(self, event: Dict[str, Any]) -> None:
        self.eventos.append(event)
        self.eventos = self.eventos[-100:]

    @classmethod
    def from_dict(cls, values: Optional[Dict[str, Any]]) -> "AIContext":
        context = cls()
        context.update(values)
        return context


@dataclass
class ConversationTurn:
    user: str
    assistant: str
    intent: str
    topic: Optional[str]
    conversation_act: Optional[str] = None
    language: str = "pt-BR"


class ShortMemory:
    """Mantem no maximo seis turnos e um contexto compacto."""

    def __init__(
        self,
        context: Optional[AIContext] = None,
        turns: Optional[List[Dict[str, Any]]] = None,
        limit: int = 6,
    ):
        self.context = context or AIContext()
        self.turns: Deque[ConversationTurn] = deque(maxlen=limit)
        for item in turns or []:
            try:
                self.turns.append(ConversationTurn(**item))
            except (TypeError, ValueError):
                continue

    def remember(self, user: str, response: Any) -> None:
        self.context.ultima_intencao = response.intent
        self.context.ultimo_assunto = response.topic or self.context.ultimo_assunto
        if getattr(response, "example_id", None):
            self.context.exemplos_recentes.append(response.example_id)
            self.context.exemplos_recentes = self.context.exemplos_recentes[-50:]
        self.turns.append(
            ConversationTurn(
                user=user[-1000:],
                assistant=response.text[-2000:],
                intent=response.intent,
                topic=response.topic,
                conversation_act=getattr(response, "conversation_act", None),
                language=getattr(response, "language", "pt-BR"),
            )
        )

    def clear_conversation(self) -> None:
        self.context.clear_conversation()
        self.turns.clear()

    def to_dict(self) -> Dict[str, Any]:
        return {
            "context": self.context.to_dict(),
            "turns": [asdict(turn) for turn in self.turns],
        }


class SessionStore:
    """Persistencia JSON pequena para o JLShell, que inicia um Python por pergunta."""

    def __init__(self, session_id: Optional[str], directory: Optional[Path] = None):
        self.session_id = session_id
        configured = os.environ.get("JLS_AI_SESSION_DIR")
        self.directory = directory or (
            Path(configured)
            if configured
            else Path(tempfile.gettempdir()) / "jls_ai_sessions"
        )

    @property
    def path(self) -> Optional[Path]:
        if not self.session_id:
            return None
        digest = hashlib.sha256(self.session_id.encode("utf-8", "replace")).hexdigest()[
            :24
        ]
        return self.directory / f"{digest}.json"

    def load(self) -> ShortMemory:
        path = self.path
        if not path or not path.is_file():
            return ShortMemory()
        try:
            payload = json.loads(path.read_text(encoding="utf-8"))
            return ShortMemory(
                AIContext.from_dict(payload.get("context")), payload.get("turns")
            )
        except (OSError, ValueError, TypeError):
            return ShortMemory()

    def save(self, memory: ShortMemory) -> None:
        path = self.path
        if not path:
            return
        try:
            path.parent.mkdir(parents=True, exist_ok=True)
            temporary = path.with_suffix(".tmp")
            temporary.write_text(
                json.dumps(memory.to_dict(), ensure_ascii=False, indent=2),
                encoding="utf-8",
            )
            temporary.replace(path)
        except OSError:
            # Memoria curta nunca pode impedir uma resposta.
            return

    def clear_all(self) -> int:
        """Remove somente os históricos JSON gerenciados pela JLS AI."""
        if not self.session_id or not self.directory.is_dir():
            return 0
        removed = 0
        for session_file in self.directory.glob("*.json"):
            try:
                session_file.unlink()
                removed += 1
            except OSError:
                continue
        return removed
