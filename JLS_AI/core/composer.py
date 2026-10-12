"""Composição de respostas a partir de decisão, conhecimento e partes reutilizáveis."""

from __future__ import annotations

from typing import Any, Dict, List, Optional, Tuple

from .confidence import ConfidencePolicy
from .context import AIContext
from .localization import Localizer
from .repetition import RepetitionController
from .response_planner import ResponsePlan
from .example_selector import ExampleSelector
from .response import AIResponse
from .rule_engine import RuleDecision
from .state import ResolvedContext
from ..agent.fixer import Fixer
from ..integration.renderers import PlainRenderer
from ..language.analyzer import JLSAnalyzer
from ..language.code_detector import CodeDetection
from ..language.formatter import JLSFormatter

SOCIAL_RESPONSE_KEYS = {
    "saudacao",
    "conversa_social",
    "conversa_retorno_positivo",
    "conversa_retorno_negativo",
    "identidade",
    "capacidades",
    "despedida",
    "agradecimento",
    "fora_dominio",
}


class ResponseComposer:
    def __init__(self, knowledge: Any):
        self.knowledge = knowledge
        self.parts = knowledge.documents["response_parts.json"]
        self.selector = ExampleSelector(
            knowledge.examples, int(knowledge.ui.get("max_recent_examples", 50))
        )
        self.fixer = Fixer(knowledge.documents["errors.json"])
        self.analyzer = JLSAnalyzer()
        self.formatter = JLSFormatter()
        self.renderer = PlainRenderer()
        self.policy = ConfidencePolicy()
        self.localizer = Localizer()
        self.repetition = RepetitionController()

    def compose(
        self,
        raw: str,
        decision: RuleDecision,
        resolved: ResolvedContext,
        detection: CodeDetection,
        context: AIContext,
        language: str = "pt-BR",
    ) -> AIResponse:
        intent = decision.intent
        topic = decision.topic or resolved.topic
        subtopic = decision.subtopic or resolved.subtopic

        if intent in SOCIAL_RESPONSE_KEYS:
            return self._social(raw, intent, topic, decision, context, language)
        if resolved.diagnostic:
            return self._diagnostic(resolved, decision, language)
        if intent in {"diagnosticar", "corrigir_codigo"}:
            return self._diagnose_or_fix(intent, resolved, decision, context)
        if intent == "formatar_codigo":
            return self._format(resolved, decision)
        if intent in {"analisar_codigo", "explicar_codigo"}:
            return self._analyze(resolved, decision)
        if intent == "explicar_diferenca":
            return self._difference(topic, decision, language)
        if intent in {
            "criar_codigo",
            "outro_exemplo",
            "explicar_uso",
            "explicar_finalidade",
            "explicacao",
        }:
            return self._topic_answer(
                intent, topic, subtopic, context, decision, language
            )
        return self._fallback(raw, detection.has_code, topic, decision)

    def compose_conversation_act(
        self,
        act: str,
        plan: ResponsePlan,
        context: AIContext,
        previous_text: str,
        decision: RuleDecision,
        language: str,
    ) -> AIResponse:
        if plan.repeat_previous:
            text = (
                previous_text
                or self.localizer.choices("acts.REPEAT_EMPTY", language)[0]
            )
            response = self._response(
                [self._paragraph(text)],
                "conversation_repeat",
                context.ultimo_assunto,
                decision,
                template_ids=[plan.id],
                confidence=0.97,
                language=language,
            )
        elif act in {"CLARIFY", "CONTINUE"} and context.ultimo_assunto:
            entry = self.knowledge.topic(context.ultimo_assunto)
            localized = (
                self.localizer.catalogs.get(language, {})
                .get("topics", {})
                .get(context.ultimo_assunto, {})
            )
            description = localized.get("description") or (entry or {}).get(
                "description", ""
            )
            intro = (
                "Vou explicar de uma forma mais simples."
                if act == "CLARIFY" and language == "pt-BR"
                else (
                    "Let me explain it in a simpler way."
                    if act == "CLARIFY"
                    else (
                        "Continuando de onde paramos:"
                        if language == "pt-BR"
                        else "Continuing from where we stopped:"
                    )
                )
            )
            sections = [self._paragraph(intro), self._paragraph(description)]
            example = self.selector.select(
                context.ultimo_assunto,
                context.subtopico_atual,
                "outro_exemplo",
                context,
            )
            if example:
                sections.extend(
                    [
                        self._heading(
                            "Exemplo" if language == "pt-BR" else "Example", "💻"
                        ),
                        self._code(example["code"]),
                    ]
                )
            response = self._response(
                sections,
                "conversation_clarify" if act == "CLARIFY" else "conversation_continue",
                context.ultimo_assunto,
                decision,
                [example["code"]] if example else [],
                example_id=example.get("id") if example else None,
                template_ids=[plan.id],
                confidence=0.94,
                language=language,
            )
        else:
            choices = self.localizer.choices(f"acts.{act}", language)
            if not choices:
                choices = self.localizer.choices("acts.CORRECT", language)
            text, template_id = self.repetition.select(f"ACT_{act}", choices, context)
            compatible_intent = {
                "GREETING": "saudacao",
                "GOODBYE": "despedida",
                "THANK": "agradecimento",
            }.get(act, f"conversation_{act.casefold()}")
            response = self._response(
                [self._paragraph(text)],
                compatible_intent,
                context.ultimo_assunto,
                decision,
                template_ids=[template_id or plan.id],
                confidence=0.97,
                language=language,
            )
        response.conversation_act = act
        response.response_plan = plan.id
        return response

    def _diagnostic(
        self, resolved: ResolvedContext, decision: RuleDecision, language: str = "pt-BR"
    ) -> AIResponse:
        error = self.knowledge.error(resolved.diagnostic)
        if not error:
            sections = [
                self._heading("Diagnóstico não catalogado", "⚠"),
                self._paragraph(
                    f"O código `{resolved.diagnostic}` não existe no catálogo verificado. "
                    "Envie a mensagem completa e o trecho relacionado."
                ),
            ]
            return self._response(
                sections,
                "erro",
                "erro",
                decision,
                sources=["src/diagnostics/jerror.cpp"],
            )
        fix = (
            self.fixer.propose(resolved.code, resolved.diagnostic)
            if resolved.code
            else None
        )
        title = (
            self.localizer.catalogs.get(language, {})
            .get("diagnostics", {})
            .get(resolved.diagnostic, error["title"])
        )
        explanation = error["explanation"]
        suggestion = error["suggestion"]
        if language == "en-US" and resolved.diagnostic == "JL003":
            explanation = "The lexer reached the end of the line or file before finding the closing quote."
            suggestion = (
                "Close the string with the same quote character used to open it."
            )
        sections = [
            self._heading(f"{resolved.diagnostic} — {title}", "⚠"),
            self._paragraph(explanation),
        ]
        code_blocks: List[str] = []
        suggestions: List[str] = []
        if fix and fix.corrected_code:
            sections.extend(
                [
                    self._heading("Correção proposta", "🛠"),
                    self._code(fix.corrected_code),
                    self._paragraph(fix.description),
                ]
            )
            code_blocks.append(fix.corrected_code)
            suggestions.append(fix.description)
        else:
            sections.append(self._tip(suggestion))
            if not resolved.code:
                sections.append(
                    self._paragraph(
                        "Envie o trecho `.jls` para eu localizar a correção."
                    )
                )
        return self._response(
            sections,
            "erro_sintaxe" if resolved.diagnostic == "JL003" else "erro",
            error.get("topic", "erro"),
            decision,
            code_blocks,
            suggestions,
            [error["source"]],
            language=language,
        )

    def _diagnose_or_fix(
        self,
        intent: str,
        resolved: ResolvedContext,
        decision: RuleDecision,
        context: AIContext,
    ) -> AIResponse:
        if not resolved.code:
            sections = [
                self._heading("Preciso do trecho JLScript", "🔎"),
                self._paragraph(
                    "Envie o código `.jls` que está apresentando o problema. "
                    "Se houver um diagnóstico `JLxxx`, envie-o também."
                ),
            ]
            return self._response(
                sections, intent, resolved.topic, decision, activity="Aguardando código"
            )
        fix = self.fixer.propose(resolved.code, None)
        if fix and fix.corrected_code:
            opening, opening_id = self._part("diagnose", context)
            sections = [
                self._heading("Análise do trecho", "🔎"),
                self._paragraph(opening),
                self._code_with_pointer(resolved.code),
                self._paragraph(fix.description),
                self._heading("Correção", "🛠"),
                self._code(fix.corrected_code),
                self._success("Correção preparada para revisão."),
            ]
            return self._response(
                sections,
                intent,
                "erro_sintaxe",
                decision,
                [fix.corrected_code],
                [fix.description],
                [fix.source],
                activity="Analisando erro",
                template_ids=[opening_id],
                confidence=max(decision.confidence, fix.confidence),
            )
        sections = [
            self._heading("Análise do código", "🔎"),
            self._code(resolved.code),
            self._warning(
                "Não encontrei uma correção determinística segura. Execute `jls lint arquivo.jls` "
                "e envie o diagnóstico completo."
            ),
        ]
        return self._response(
            sections,
            intent,
            resolved.topic,
            decision,
            sources=["src/application/cli/jls_cli_source.cpp"],
            activity="Analisando código",
        )

    def _format(self, resolved: ResolvedContext, decision: RuleDecision) -> AIResponse:
        if not resolved.code:
            sections = [
                self._heading("Formatação", "✨"),
                self._paragraph("Envie o trecho `.jls` que deseja formatar."),
            ]
            return self._response(
                sections,
                "formatar_codigo",
                resolved.topic,
                decision,
                activity="Aguardando código",
            )
        formatted = self.formatter.format(resolved.code)
        sections = [
            self._heading("Código formatado", "✨"),
            self._code(formatted),
            self._success("A formatação preservou strings e a lógica do trecho."),
        ]
        return self._response(
            sections,
            "formatar_codigo",
            resolved.topic,
            decision,
            [formatted],
            ["Revise a proposta antes de aplicá-la."],
            ["JLS_AI/language/formatter.py"],
            activity="Formatando código",
        )

    def _analyze(self, resolved: ResolvedContext, decision: RuleDecision) -> AIResponse:
        code = resolved.code
        if not code:
            return self._response(
                [
                    self._heading("Análise", "🔎"),
                    self._paragraph("Envie um trecho `.jls` para análise."),
                ],
                "analisar_codigo",
                resolved.topic,
                decision,
                activity="Aguardando código",
            )
        analysis = self.analyzer.analyze_code(code)
        details: List[str] = []
        if analysis.symbols.variables:
            details.append("Variáveis: " + ", ".join(analysis.symbols.variables) + ".")
        if analysis.symbols.functions:
            details.append("Funções: " + ", ".join(analysis.symbols.functions) + ".")
        if analysis.symbols.imports:
            details.append("Imports: " + ", ".join(analysis.symbols.imports) + ".")
        if "mostrar" in code:
            details.append("`mostrar(...)` envia seus argumentos ao console.")
        sections = [self._heading("Análise do código", "🔎"), self._code(code)]
        sections.extend(self._paragraph(detail) for detail in details)
        sections.append(
            self._tip("Use `jls lint arquivo.jls` para validar com o parser oficial.")
        )
        return self._response(
            sections,
            "explicar_codigo",
            resolved.topic,
            decision,
            sources=[
                "src/runtime/core/builtin.cpp",
                "src/application/cli/jls_cli_source.cpp",
            ],
            activity="Analisando código",
        )

    def _difference(
        self, topic: Optional[str], decision: RuleDecision, language: str = "pt-BR"
    ) -> AIResponse:
        difference = self.parts.get("differences", {}).get(topic or "")
        if not difference:
            return self._fallback("diferença", False, topic, decision)
        text = difference["text"]
        if language == "en-US" and topic == "variavel":
            text = "`va` and `let` declare mutable values in the current `Scope`. `ins` is also accepted, but it currently uses the same mutable storage, so this version does not guarantee immutability."
        sections = [
            self._heading("Diferença" if language == "pt-BR" else "Difference", "📘"),
            self._paragraph(text),
        ]
        return self._response(
            sections,
            "explicar_diferenca",
            topic,
            decision,
            template_ids=[difference["id"]],
            language=language,
        )

    def _topic_answer(
        self,
        intent: str,
        topic: Optional[str],
        subtopic: Optional[str],
        context: AIContext,
        decision: RuleDecision,
        language: str = "pt-BR",
    ) -> AIResponse:
        entry = self.knowledge.topic(topic)
        if not entry:
            return self._fallback("assunto", False, topic, decision)
        opening_kind = (
            "other"
            if intent == "outro_exemplo"
            else ("create" if intent == "criar_codigo" else "explain")
        )
        opening, opening_id = self._part(opening_kind, context)
        localized = (
            self.localizer.catalogs.get(language, {})
            .get("topics", {})
            .get(topic or "", {})
        )
        if language == "en-US":
            opening = "Here is a practical and valid way to understand it."
        title = localized.get("title") or self.parts.get("topic_titles", {}).get(
            topic or "", (topic or "JLScript").replace("_", " ").title()
        )
        description = localized.get("description") or entry["description"]
        sections: List[Dict[str, Any]] = [
            self._heading(title, "📘"),
            self._paragraph(opening),
        ]
        if intent != "outro_exemplo":
            sections.append(self._paragraph(description))

        example = self.selector.select(topic, subtopic, intent, context)
        if example:
            sections.extend(
                [
                    self._heading(
                        "Exemplo" if language == "pt-BR" else "Example", "💻"
                    ),
                    self._code(example["code"]),
                ]
            )
        elif entry.get("examples"):
            sections.extend(
                [
                    self._heading(
                        "Exemplo" if language == "pt-BR" else "Example", "💻"
                    ),
                    self._code(entry["examples"][0]),
                ]
            )

        tip = self._tip_for(topic, context)
        template_ids = [opening_id]
        if tip:
            sections.append(self._tip(localized.get("tip") or tip["text"]))
            template_ids.append(tip["id"])
        if entry.get("limitations"):
            sections.append(self._warning(entry["limitations"]))
        return self._response(
            sections,
            intent,
            topic,
            decision,
            [example["code"]] if example else [],
            sources=entry.get("sources", []),
            activity="Preparando exemplo JLScript" if example else None,
            example_id=example.get("id") if example else None,
            template_ids=template_ids,
            language=language,
        )

    def _social(
        self,
        raw: str,
        intent: str,
        topic: Optional[str],
        decision: RuleDecision,
        context: AIContext,
        language: str = "pt-BR",
    ) -> AIResponse:
        choices = self.knowledge.responses.get(intent, [])
        recent = set(context.respostas_recentes)
        available = [
            (index, value)
            for index, value in enumerate(choices)
            if f"RESP_{intent.upper()}_{index + 1:03d}" not in recent
        ] or list(enumerate(choices))
        base = sum(raw.encode("utf-8", "replace")) % max(1, len(available))
        index, text = (
            available[base] if available else (0, "Como posso ajudar com JLScript?")
        )
        template_id = f"RESP_{intent.upper()}_{index + 1:03d}"
        context.respostas_recentes.append(template_id)
        context.respostas_recentes = context.respostas_recentes[-12:]
        section = self._paragraph(text)
        return self._response(
            [section],
            intent,
            topic,
            decision,
            template_ids=[template_id],
            language=language,
        )

    def _fallback(
        self, raw: str, has_code: bool, topic: Optional[str], decision: RuleDecision
    ) -> AIResponse:
        key = "fallback_codigo" if has_code else "fallback"
        choices = self.knowledge.responses.get(key, [])
        index = sum(raw.encode("utf-8", "replace")) % max(1, len(choices))
        text = choices[index] if choices else "Não encontrei uma resposta segura."
        return self._response(
            [self._paragraph(text)],
            "fallback",
            topic,
            decision,
            template_ids=[f"RESP_{key.upper()}_{index + 1:03d}"],
            confidence=min(decision.confidence, 0.49),
        )

    def _part(self, kind: str, context: AIContext) -> Tuple[str, str]:
        choices = self.parts.get("openings", {}).get(kind, [])
        recent = set(context.aberturas_recentes)
        available = [item for item in choices if item["id"] not in recent] or choices
        selected = available[0]
        context.aberturas_recentes.append(selected["id"])
        context.aberturas_recentes = context.aberturas_recentes[-8:]
        return selected["text"], selected["id"]

    def _tip_for(
        self, topic: Optional[str], context: AIContext
    ) -> Optional[Dict[str, str]]:
        choices = self.parts.get("tips", {}).get(topic or "", [])
        if not choices:
            return None
        recent = set(context.respostas_recentes)
        selected = next(
            (item for item in choices if item["id"] not in recent), choices[0]
        )
        context.respostas_recentes.append(selected["id"])
        context.respostas_recentes = context.respostas_recentes[-12:]
        return selected

    def _response(
        self,
        sections: List[Dict[str, Any]],
        intent: str,
        topic: Optional[str],
        decision: RuleDecision,
        code_blocks: Optional[List[str]] = None,
        suggestions: Optional[List[str]] = None,
        sources: Optional[List[str]] = None,
        activity: Optional[str] = None,
        example_id: Optional[str] = None,
        template_ids: Optional[List[str]] = None,
        confidence: Optional[float] = None,
        language: str = "pt-BR",
    ) -> AIResponse:
        score = self.policy.clamp(
            confidence if confidence is not None else decision.confidence
        )
        return AIResponse(
            text=self.renderer.render(sections),
            intent=intent,
            topic=topic,
            confidence=score,
            confidence_level=self.policy.level(score),
            code_blocks=code_blocks or [],
            suggestions=suggestions or [],
            sources=list(dict.fromkeys(sources or [])),
            sections=sections,
            activity=activity,
            rule_id=decision.rule_id,
            example_id=example_id,
            response_template_ids=template_ids or [],
            language=language,
        )

    @staticmethod
    def _heading(text: str, emoji: str) -> Dict[str, Any]:
        return {"kind": "heading", "text": text, "emoji": emoji}

    @staticmethod
    def _paragraph(text: str) -> Dict[str, Any]:
        return {"kind": "paragraph", "text": text}

    @staticmethod
    def _code(text: str) -> Dict[str, Any]:
        return {"kind": "code", "text": text, "language": "jls"}

    @staticmethod
    def _tip(text: str) -> Dict[str, Any]:
        return {"kind": "tip", "text": text}

    @staticmethod
    def _warning(text: str) -> Dict[str, Any]:
        return {"kind": "warning", "text": text}

    @staticmethod
    def _success(text: str) -> Dict[str, Any]:
        return {"kind": "success", "text": text}

    @classmethod
    def _code_with_pointer(cls, code: str) -> Dict[str, Any]:
        first = code.splitlines()[0] if code.splitlines() else code
        quote_positions = [
            position
            for position in (first.find("'"), first.find('"'), first.find("`"))
            if position >= 0
        ]
        position = min(quote_positions) if quote_positions else 0
        pointer = " " * position + "^" * max(1, len(first) - position)
        return cls._code(f"1 | {first}\n    {pointer}")
