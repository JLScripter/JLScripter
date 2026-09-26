"""Classificador de intencao principal separado da classificacao de assunto."""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from typing import Any, Dict, List, Optional

from .confidence import ConfidencePolicy
from .normalizer import NormalizedMessage
from .scoring import score_intent


@dataclass
class IntentResult:
    intent: str
    score: float
    reasons: List[str] = field(default_factory=list)
    alternatives: List[Dict[str, Any]] = field(default_factory=list)


class IntentClassifier:
    def __init__(
        self,
        definitions: List[Dict[str, Any]],
        known_error_codes: Optional[set[str]] = None,
    ):
        self.definitions = definitions
        self.known_error_codes = known_error_codes or set()
        self.policy = ConfidencePolicy()

    def classify(self, message: NormalizedMessage) -> IntentResult:
        error_match = re.search(r"\bJL\d{3}\b", message.raw, re.IGNORECASE)
        if error_match:
            code = error_match.group(0).upper()
            intent = "erro_sintaxe" if code == "JL003" else "erro"
            return IntentResult(
                intent,
                0.96 if code in self.known_error_codes else 0.88,
                [f"diagnostic:{code}"],
            )

        scored: List[tuple[float, str, List[str], str]] = []
        for definition in self.definitions:
            score, reasons = score_intent(definition, message)
            scored.append(
                (score, definition["id"], reasons, definition.get("role", "intent"))
            )
        scored.sort(key=lambda item: (-item[0], item[1]))

        if message.has_code:
            action_words = {
                "arruma",
                "corrige",
                "corrigir",
                "formata",
                "formatar",
                "explica",
                "explicar",
                "erro",
                "funciona",
                "completa",
            }
            if not set(message.tokens) & action_words and (
                not scored or scored[0][0] < 0.78
            ):
                return IntentResult("explicar_codigo", 0.82, ["code_only"])

        action_candidates = [item for item in scored if item[3] != "topic"]
        topic_candidates = [item for item in scored if item[3] == "topic"]
        if action_candidates and action_candidates[0][0] >= self.policy.medium:
            best_score, best_intent, reasons, _ = action_candidates[0]
        elif topic_candidates and topic_candidates[0][0] >= self.policy.medium:
            best_score, topic_intent, reasons, _ = topic_candidates[0]
            best_intent = "explicacao"
            reasons = [f"topic_intent:{topic_intent}", *reasons]
        else:
            best_score, best_intent, reasons, _ = (
                scored[0] if scored else (0.0, "fallback", [], "intent")
            )
        alternatives = [
            {"intent": item[1], "score": round(item[0], 4)}
            for item in scored
            if item[1] != best_intent and item[0] > 0
        ][:3]
        if best_score < self.policy.medium:
            return IntentResult("fallback", best_score, reasons, alternatives)
        return IntentResult(
            best_intent, self.policy.clamp(best_score), reasons, alternatives
        )
