"""Máquina de estados pequena para tarefas e referências conversacionais."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import List, Optional, Set

from .context import AIContext
from .semantic import SemanticAnalysis
from ..language.code_detector import CodeDetection


PENDING_TO_INTENT = {
    "ANALYZE_ERROR": "diagnosticar",
    "ANALYZE_CODE": "analisar_codigo",
    "FIX_CODE": "corrigir_codigo",
    "FORMAT_CODE": "formatar_codigo",
}

INTENT_TO_PENDING = {
    "diagnosticar": ("ANALYZING_ERROR", "ANALYZE_ERROR"),
    "analisar_codigo": ("ANALYZING_CODE", "ANALYZE_CODE"),
    "corrigir_codigo": ("FIXING_CODE", "FIX_CODE"),
    "formatar_codigo": ("FORMATTING_CODE", "FORMAT_CODE"),
}


@dataclass
class ResolvedContext:
    contexts: Set[str] = field(default_factory=set)
    code: str = ""
    diagnostic: Optional[str] = None
    topic: Optional[str] = None
    subtopic: Optional[str] = None
    forced_intent: Optional[str] = None
    forced_rule: Optional[str] = None
    reasons: List[str] = field(default_factory=list)


class ConversationStateManager:
    MAX_INCOMPATIBLE = 3
    MAX_CONTEXT_AGE = 12

    def __init__(self, context: AIContext):
        self.context = context

    def resolve(
        self,
        detection: CodeDetection,
        semantics: SemanticAnalysis,
        diagnostic: Optional[str],
    ) -> ResolvedContext:
        state = self.context
        state.idade_contexto += 1
        contexts = set(detection.signals)
        reasons: List[str] = []

        if "CANCEL" in semantics.semantics:
            self.clear_task()
            reasons.append("task_cancelled")

        if diagnostic:
            contexts.add("DIAGNOSTIC")
            state.erro_atual = diagnostic
            state.estado_tarefa = "ANALYZING_ERROR"
            state.tarefa_atual = "ANALYZE_ERROR"
            reasons.append("official_diagnostic")

        code = detection.code
        if code:
            state.codigo_atual = code
            state.conteudo = code
            state.estado_tarefa = (
                "ANALYZING_ERROR" if detection.possible_error else "ANALYZING_CODE"
            )
            state.mensagens_incompativeis = 0
            state.idade_contexto = 0
            reasons.append("current_message_code")

        reference = "REFERENCE" in semantics.semantics
        if not code and reference and (state.codigo_atual or state.conteudo):
            code = state.codigo_atual or state.conteudo or ""
            contexts.add("REFERENCE_RESOLVED")
            reasons.append("reference_to_current_code")
        action_reuses_code = bool(
            semantics.semantics
            & {"FIX", "FORMAT", "ANALYZE", "ASK_CAUSE", "EXECUTION_PROBLEM"}
        )
        if not code and action_reuses_code and state.codigo_atual:
            code = state.codigo_atual
            contexts.add("REFERENCE_RESOLVED")
            reasons.append("action_uses_current_code")

        forced_intent: Optional[str] = None
        forced_rule: Optional[str] = None
        if state.acao_pendente and state.entrada_esperada == "JLS_CODE":
            contexts.add("PENDING_CODE_INPUT")
            if detection.has_code:
                forced_intent = PENDING_TO_INTENT.get(state.acao_pendente)
                forced_rule = "R901_PENDING_TASK"
                reasons.append("pending_action_consumed")
                state.mensagens_incompativeis = 0
            elif not reference:
                state.mensagens_incompativeis += 1
                if state.mensagens_incompativeis >= self.MAX_INCOMPATIBLE:
                    self.clear_task()
                    contexts.discard("PENDING_CODE_INPUT")
                    reasons.append("pending_action_expired")

        if diagnostic:
            forced_intent = "erro_sintaxe" if diagnostic == "JL003" else "erro"
            forced_rule = "R900_OFFICIAL_DIAGNOSTIC"
        elif detection.possible_error:
            contexts.add("POSSIBLE_SYNTAX_ERROR")

        topic = semantics.primary_topic or state.ultimo_assunto
        subtopic = semantics.primary_subtopic or state.subtopico_atual
        if semantics.primary_topic:
            if state.ultimo_assunto and state.ultimo_assunto != semantics.primary_topic:
                reasons.append("topic_changed")
                state.pilha_contexto.append(
                    {
                        "topic": state.ultimo_assunto,
                        "subtopic": state.subtopico_atual,
                        "reason": "topic_changed",
                    }
                )
                state.pilha_contexto = state.pilha_contexto[-12:]
            state.ultimo_assunto = semantics.primary_topic
            state.subtopico_atual = semantics.primary_subtopic
            state.idade_contexto = 0
        elif "OTHER_EXAMPLE" in semantics.semantics or reference:
            if topic:
                contexts.add("CONVERSATION_CONTEXT")
                reasons.append("recent_topic")

        if state.idade_contexto > self.MAX_CONTEXT_AGE and not state.acao_pendente:
            state.ultimo_assunto = None
            state.subtopico_atual = None
            topic = None
            subtopic = None
            reasons.append("topic_context_expired")

        return ResolvedContext(
            contexts=contexts,
            code=code,
            diagnostic=diagnostic,
            topic=topic,
            subtopic=subtopic,
            forced_intent=forced_intent,
            forced_rule=forced_rule,
            reasons=reasons,
        )

    def after_decision(
        self, intent: str, topic: Optional[str], subtopic: Optional[str], has_code: bool
    ) -> None:
        state = self.context
        if topic:
            state.ultimo_assunto = topic
        if subtopic:
            state.subtopico_atual = subtopic
        if intent in INTENT_TO_PENDING and not has_code:
            mode, action = INTENT_TO_PENDING[intent]
            state.estado_tarefa = mode
            state.tarefa_atual = action
            state.acao_pendente = action
            state.entrada_esperada = "JLS_CODE"
            state.mensagens_incompativeis = 0
        elif intent in INTENT_TO_PENDING and has_code:
            state.estado_tarefa = "IDLE"
            state.tarefa_atual = None
            state.acao_pendente = None
            state.entrada_esperada = None
            state.mensagens_incompativeis = 0
        elif intent == "outro_exemplo":
            state.estado_tarefa = "GENERATING_EXAMPLE"
        elif intent in {
            "criar_codigo",
            "explicacao",
            "explicar_uso",
            "explicar_finalidade",
            "explicar_diferenca",
        }:
            state.estado_tarefa = "EXPLAINING"

    def clear_task(self) -> None:
        self.context.estado_tarefa = "IDLE"
        self.context.tarefa_atual = None
        self.context.acao_pendente = None
        self.context.entrada_esperada = None
        self.context.mensagens_incompativeis = 0
