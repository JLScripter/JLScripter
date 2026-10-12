"""Orquestrador do pipeline semântico determinístico da JLS AI."""

from __future__ import annotations

import re
from pathlib import Path
from typing import Any, Dict, Optional

from ..commands import CommandParser, CommandRegistry, CommandRouter
from .composer import ResponseComposer
from .conversation_act import ConversationActDetector
from .context import AIContext, SessionStore, ShortMemory
from .domains import DomainClassifier
from .entity_memory import EntityMemory
from .knowledge import KnowledgeBase
from .localization import Localizer
from .normalizer import NormalizedMessage, Normalizer
from .response import AIResponse
from .response_planner import ResponsePlanner
from .rule_engine import RuleDecision, SemanticRuleEngine
from .self_check import SelfCheck
from .settings import SettingsManager
from .state import ConversationStateManager
from ..language.code_detector import CodeDetector
from ..language.language_mapper import LanguageMapper


class JLSAIEngine:
    """API estável: ``process(message, context) -> AIResponse``."""

    FOREIGN_DOMAINS = re.compile(
        r"\b(?:python|javascript|typescript|java|c\+\+|csharp|php|ruby|go|rust)\b",
        re.I,
    )
    GENERAL_OUT_OF_DOMAIN = re.compile(
        r"\b(?:capital|franca|receita|futebol|clima|presidente|historia geral)\b",
        re.I,
    )

    def __init__(
        self,
        data_dir: Optional[Path] = None,
        session_id: Optional[str] = None,
        persist_memory: bool = True,
        settings_path: Optional[Path] = None,
        workspace_root: Optional[Path] = None,
    ):
        self.knowledge = KnowledgeBase(data_dir)
        self.normalizer = Normalizer(self.knowledge.abbreviations)
        self.code_detector = CodeDetector()
        self.language_mapper = LanguageMapper(self.knowledge.semantic_tokens)
        self.rule_engine = SemanticRuleEngine(self.knowledge.rules)
        self.composer = ResponseComposer(self.knowledge)
        self.localizer = Localizer()
        self.settings = SettingsManager(settings_path, workspace_root=workspace_root)
        self.command_parser = CommandParser()
        self.command_registry = CommandRegistry()
        self.command_router = CommandRouter(
            self.command_registry, self.settings, self.localizer, self.knowledge
        )
        self.conversation_act_detector = ConversationActDetector()
        self.response_planner = ResponsePlanner()
        self.self_check = SelfCheck()
        self.domain_classifier = DomainClassifier()
        self.entity_memory = EntityMemory()
        self.store = SessionStore(session_id) if persist_memory else None
        self.memory = self.store.load() if self.store else ShortMemory()

    def process(
        self,
        message: str,
        context: Optional[AIContext | Dict[str, Any]] = None,
        debug: bool = False,
    ):
        self._merge_context(context)
        configured_language = self.settings.language
        command = self.command_parser.parse(message)
        if command:
            language = self.language_mapper.detector.detect(
                message, configured_language
            )
            response = self.command_router.execute(command, self.memory, language)
            if self.store:
                if response.command_id in {"CMD_CLEAR", "CMD_RESET"}:
                    self.store.clear_all()
                self.store.save(self.memory)
            return response

        effective_debug = debug or self.settings.feature("debug")
        state = ConversationStateManager(self.memory.context)
        pending_code = self.memory.context.entrada_esperada == "JLS_CODE"
        detection = self.code_detector.detect(message, pending_code=pending_code)

        natural = self.normalizer.normalize(detection.natural_text)
        normalized = NormalizedMessage(
            raw=message,
            natural=detection.natural_text,
            normalized=natural.normalized,
            code_blocks=detection.code_blocks,
            has_code=detection.has_code,
        )
        mapping = self.language_mapper.analyze(normalized, configured_language)
        semantic = mapping.semantic
        language = mapping.language
        self.memory.context.idioma_resposta = language
        if self.settings.feature("entity_memory"):
            self.entity_memory.update(self.memory.context, message, semantic)
        conversation_act = (
            self.conversation_act_detector.detect(normalized.normalized, semantic)
            if self.settings.feature("acknowledgement_detection")
            else None
        )
        diagnostic = self._diagnostic_code(message, self.memory.context)
        resolved = state.resolve(detection, semantic, diagnostic)

        if conversation_act and conversation_act.primary and conversation_act.pure:
            if conversation_act.primary == "STOP":
                state.clear_task()
            plan = self.response_planner.for_act(conversation_act.primary)
            decision = RuleDecision(
                f"CA_{conversation_act.primary}",
                f"conversation_{conversation_act.primary.casefold()}",
                self.memory.context.ultimo_assunto,
                self.memory.context.subtopico_atual,
                conversation_act.confidence,
                ["pure_conversation_act", *conversation_act.matched_patterns],
                [],
            )
            previous = self.memory.turns[-1].assistant if self.memory.turns else ""
            response = self.composer.compose_conversation_act(
                conversation_act.primary,
                plan,
                self.memory.context,
                previous,
                decision,
                language,
            )
            check = self.self_check.validate(response, plan, language)
            response.self_check = {
                "passed": check.passed,
                "checks": check.checks,
                "failures": check.failures,
            }
            if not check.passed:
                choices = self.localizer.choices("acts.ACKNOWLEDGE", language)
                response = AIResponse(
                    text=choices[0],
                    intent="conversation_acknowledge",
                    topic=self.memory.context.ultimo_assunto,
                    confidence=0.99,
                    confidence_level="alta",
                    sections=[{"kind": "paragraph", "text": choices[0]}],
                    conversation_act="ACKNOWLEDGE",
                    language=language,
                    response_plan="PLAN_ACK_SAFE_FALLBACK",
                    self_check={"passed": True, "checks": ["safe_fallback"]},
                )
            response.domains = self.domain_classifier.classify(normalized.normalized)
            response.subtopic = self.memory.context.subtopico_atual
            self.memory.context.atos_conversa_recentes.append(conversation_act.primary)
            self.memory.context.atos_conversa_recentes = (
                self.memory.context.atos_conversa_recentes[-12:]
            )
            if effective_debug:
                response.debug = self._debug_payload(
                    message,
                    normalized,
                    detection,
                    semantic,
                    resolved,
                    response,
                    0.0,
                    [],
                    conversation_act,
                    language,
                    None,
                )
                response.debug_text = self._format_debug(response.debug)
            self.memory.remember(message, response)
            if self.store:
                self.store.save(self.memory)
            return response

        knowledge_topic, topic_score, topic_reasons = self.knowledge.detect_topic(
            normalized.normalized, resolved.code
        )
        context_topic = (
            self._relation_topic(semantic)
            or semantic.primary_topic
            or knowledge_topic
            or resolved.topic
        )

        social_follow_up = self._social_follow_up(normalized.normalized)
        forced_intent = resolved.forced_intent or social_follow_up
        forced_rule = resolved.forced_rule or (
            "R902_SOCIAL_FOLLOW_UP" if social_follow_up else None
        )
        if (
            conversation_act
            and conversation_act.primary == "CHANGE_TOPIC"
            and semantic.primary_topic
        ):
            forced_intent = "explicacao"
            forced_rule = "CA_CHANGE_TOPIC"
        decision = self.rule_engine.decide(
            semantic,
            resolved.contexts,
            context_topic=context_topic,
            forced_intent=forced_intent,
            forced_rule=forced_rule,
        )
        if not decision.subtopic and resolved.subtopic:
            decision.subtopic = resolved.subtopic

        if self._out_of_domain(
            normalized.normalized,
            decision,
            detection.has_code,
            diagnostic,
        ):
            decision = RuleDecision(
                "R990_OUT_OF_DOMAIN",
                "fora_dominio",
                None,
                None,
                0.98,
                ["foreign_or_general_domain"],
                decision.candidates,
            )

        response = self.composer.compose(
            message, decision, resolved, detection, self.memory.context, language
        )
        if conversation_act and conversation_act.primary:
            response.conversation_act = conversation_act.primary
            response.response_plan = "PLAN_ACT_PLUS_TECHNICAL"
            self.memory.context.atos_conversa_recentes.append(conversation_act.primary)
            self.memory.context.atos_conversa_recentes = (
                self.memory.context.atos_conversa_recentes[-12:]
            )
        response.language = language
        response.subtopic = decision.subtopic
        response.domains = self.domain_classifier.classify(normalized.normalized)
        check = self.self_check.validate(response, None, language)
        response.self_check = {
            "passed": check.passed,
            "checks": check.checks,
            "failures": check.failures,
        }
        state.after_decision(
            response.intent,
            response.topic,
            decision.subtopic,
            bool(resolved.code),
        )

        if effective_debug:
            response.debug = self._debug_payload(
                message,
                normalized,
                detection,
                semantic,
                resolved,
                response,
                topic_score,
                topic_reasons,
                conversation_act,
                language,
                decision,
            )
            response.debug_text = self._format_debug(response.debug)

        self.memory.remember(message, response)
        if self.store:
            self.store.save(self.memory)
        return response

    def _debug_payload(
        self,
        message: str,
        normalized: NormalizedMessage,
        detection: Any,
        semantic: Any,
        resolved: Any,
        response: AIResponse,
        topic_score: float,
        topic_reasons: list[str],
        conversation_act: Any,
        language: str,
        decision: Optional[RuleDecision],
    ) -> Dict[str, Any]:
        return {
            "input": message,
            "normalized_input": normalized.normalized,
            "language": language,
            "conversation_act": conversation_act.primary if conversation_act else None,
            "conversation_acts": conversation_act.acts if conversation_act else [],
            "conversation_act_pure": (
                conversation_act.pure if conversation_act else False
            ),
            "command": None,
            "detected_code": {
                "has_code": detection.has_code,
                "kind": detection.signals,
                "blocks": detection.code_blocks,
                "confidence": detection.confidence,
                "possible_error": detection.possible_error,
            },
            "tokens": semantic.lexical_tokens,
            "semantic_tokens": [
                {
                    "id": token.id,
                    "semantic": token.semantic,
                    "pattern": token.pattern,
                    "topic": token.topic,
                    "subtopic": token.subtopic,
                }
                for token in semantic.tokens
            ],
            "relations": semantic.relations,
            "state": self.memory.context.to_dict(),
            "pending_action": self.memory.context.acao_pendente,
            "expected_input": self.memory.context.entrada_esperada,
            "context_reasons": resolved.reasons,
            "topic": response.topic,
            "topic_score": topic_score,
            "topic_reasons": topic_reasons,
            "intent": response.intent,
            "candidate_rules": [
                candidate.to_dict()
                for candidate in (decision.candidates if decision else [])
            ],
            "selected_rule": response.rule_id,
            "confidence": response.confidence,
            "knowledge_ids": self._knowledge_ids(response.topic, resolved.diagnostic),
            "example_id": response.example_id,
            "response_template_ids": response.response_template_ids,
            "domains": response.domains,
            "response_plan": response.response_plan,
            "self_check": response.self_check,
            "decision_reason": (
                decision.reasons if decision else ["conversation_act_priority"]
            ),
        }

    def _merge_context(self, context: Optional[AIContext | Dict[str, Any]]) -> None:
        previous_file = self.memory.context.arquivo
        if isinstance(context, AIContext):
            values = context.to_dict()
            self.memory.context.update(values)
        elif isinstance(context, dict):
            values = context
            self.memory.context.update(values)
        else:
            values = {}
        incoming_file = values.get(
            "current_file", values.get("file", values.get("arquivo"))
        )
        if previous_file and incoming_file and str(previous_file) != str(incoming_file):
            state = self.memory.context
            state.codigo_atual = values.get(
                "current_code", values.get("content", values.get("conteudo"))
            )
            state.erro_atual = None
            state.acao_pendente = None
            state.entrada_esperada = None
            state.tarefa_atual = None
            state.estado_tarefa = "IDLE"
            state.mensagens_incompativeis = 0
        if self.memory.context.conteudo and not self.memory.context.codigo_atual:
            self.memory.context.codigo_atual = self.memory.context.conteudo

    @staticmethod
    def _diagnostic_code(message: str, context: AIContext) -> Optional[str]:
        match = re.search(r"\bJL\d{3}\b", message, re.I)
        if match:
            return match.group(0).upper()
        if context.diagnosticos and re.search(
            r"\b(?:isso|esse|essa|erro|diagnostico)\b", message, re.I
        ):
            code = context.diagnosticos[-1].get("code")
            return str(code).upper() if code else None
        return None

    def _social_follow_up(self, text: str) -> Optional[str]:
        if self.memory.context.ultima_intencao != "conversa_social":
            return None
        cleaned = text.strip(" .!?\t\r\n")
        if re.fullmatch(
            r"(?:sim|sim tudo bem|tudo bem|tudo certo|estou bem|to bem|ta tudo bem|bem)",
            cleaned,
        ):
            return "conversa_retorno_positivo"
        if re.fullmatch(
            r"(?:nao|nao muito|mais ou menos|estou mal|to mal|nada bem|mal)",
            cleaned,
        ):
            return "conversa_retorno_negativo"
        return None

    def _out_of_domain(
        self,
        text: str,
        decision: RuleDecision,
        has_code: bool,
        diagnostic: Optional[str],
    ) -> bool:
        if self.FOREIGN_DOMAINS.search(text):
            return True
        if has_code or diagnostic or decision.topic:
            return False
        return decision.intent == "fallback" and bool(
            self.GENERAL_OUT_OF_DOMAIN.search(text)
        )

    def _knowledge_ids(
        self, topic: Optional[str], diagnostic: Optional[str]
    ) -> list[str]:
        values: list[str] = []
        entry = self.knowledge.topic(topic)
        if entry:
            values.append(entry["id"])
        error = self.knowledge.error(diagnostic)
        if error:
            values.append(error["code"])
        return values

    @staticmethod
    def _relation_topic(semantic: Any) -> Optional[str]:
        """Resolve o assunto comum quando a relação envolve vários subtópicos."""
        if "ASK_DIFFERENCE" not in semantic.semantics:
            return None
        variable_declarations = {"TOPIC_VA", "TOPIC_LET", "TOPIC_INS"}
        if len(semantic.semantics & variable_declarations) >= 2:
            return "variavel"
        return None

    @staticmethod
    def _format_debug(debug: Dict[str, Any]) -> str:
        semantic_tokens = [
            f"{item['id']} ({item['semantic']})"
            for item in debug.get("semantic_tokens", [])
        ]
        selected = next(
            (
                item
                for item in debug.get("candidate_rules", [])
                if item.get("rule") == debug.get("selected_rule")
            ),
            {},
        )
        state = debug.get("state", {})
        lines = [
            "Mensagem:",
            str(debug.get("input", "")),
            "",
            "Normalizada:",
            str(debug.get("normalized_input", "")),
            "",
            "Idioma / Ato de conversa:",
            f"{debug.get('language', '-')} / {debug.get('conversation_act') or '-'}",
            "",
            "Código detectado:",
            str(debug.get("detected_code", {}).get("kind", [])),
            "",
            "Tokens lexicais:",
            ", ".join(debug.get("tokens", [])) or "-",
            "",
            "Tokens semânticos:",
            "\n".join(semantic_tokens) or "-",
            "",
            "Relações:",
            ", ".join(debug.get("relations", [])) or "-",
            "",
            "Estado:",
            f"modo={state.get('estado_tarefa', 'IDLE')}; tópico={state.get('ultimo_assunto') or '-'}",
            f"entidades={state.get('entidades', {})}; pilha={state.get('pilha_contexto', [])}",
            "",
            "Ação pendente:",
            str(debug.get("pending_action") or "-"),
            "",
            "Regra selecionada:",
            str(debug.get("selected_rule") or "-"),
            "",
            "Intent / Topic / Confidence:",
            f"{debug.get('intent')} / {debug.get('topic') or '-'} / {debug.get('confidence', 0):.2f}",
            "",
            "Motivo:",
            " + ".join(selected.get("reasons", []) or debug.get("decision_reason", []))
            or "nenhuma regra superou o limiar",
            "",
            "Domínios / Plano / Self-check:",
            f"{debug.get('domains', [])} / {debug.get('response_plan') or '-'} / {debug.get('self_check', {})}",
            "",
            "Conhecimento / Exemplo / Templates:",
            f"{debug.get('knowledge_ids', [])} / {debug.get('example_id') or '-'} / {debug.get('response_template_ids', [])}",
        ]
        return "\n".join(lines)
