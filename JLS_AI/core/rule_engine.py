"""Interpreta regras declarativas e produz uma decisão explicável."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any, Dict, List, Optional, Set

from .semantic import SemanticAnalysis


@dataclass
class RuleCandidate:
    id: str
    intent: str
    topic: Optional[str]
    score: float
    accepted: bool
    reasons: List[str] = field(default_factory=list)

    def to_dict(self) -> Dict[str, Any]:
        return {
            "rule": self.id,
            "intent": self.intent,
            "topic": self.topic,
            "score": round(self.score, 4),
            "accepted": self.accepted,
            "reasons": self.reasons,
        }


@dataclass
class RuleDecision:
    rule_id: Optional[str]
    intent: str
    topic: Optional[str]
    subtopic: Optional[str]
    confidence: float
    reasons: List[str]
    candidates: List[RuleCandidate]


class SemanticRuleEngine:
    def __init__(self, rules: List[Dict[str, Any]]):
        self.rules = rules

    def decide(
        self,
        analysis: SemanticAnalysis,
        contexts: Set[str],
        context_topic: Optional[str] = None,
        forced_intent: Optional[str] = None,
        forced_rule: Optional[str] = None,
    ) -> RuleDecision:
        semantics = analysis.semantics
        # O orquestrador pode resolver um tópico relacional mais específico
        # (por exemplo, o ancestral comum de ``va`` e ``ins``). Nesse caso ele
        # deve prevalecer sobre o último token de tópico encontrado.
        topic = context_topic or analysis.primary_topic
        candidates = [
            self._evaluate(rule, semantics, contexts, topic) for rule in self.rules
        ]
        accepted = [candidate for candidate in candidates if candidate.accepted]
        accepted.sort(
            key=lambda candidate: (
                -candidate.score,
                -self._priority(candidate.id),
                candidate.id,
            )
        )
        selected = accepted[0] if accepted else None
        if forced_intent:
            return RuleDecision(
                forced_rule or "R900_CONTEXT_OVERRIDE",
                forced_intent,
                topic,
                analysis.primary_subtopic,
                0.97,
                ["context_priority_override"],
                candidates,
            )
        if not selected:
            return RuleDecision(
                None, "fallback", topic, analysis.primary_subtopic, 0.20, [], candidates
            )
        return RuleDecision(
            selected.id,
            selected.intent,
            selected.topic,
            analysis.primary_subtopic,
            selected.score,
            selected.reasons,
            candidates,
        )

    def _evaluate(
        self,
        rule: Dict[str, Any],
        semantics: Set[str],
        contexts: Set[str],
        topic: Optional[str],
    ) -> RuleCandidate:
        reasons: List[str] = []
        missing = [item for item in rule.get("requires", []) if item not in semantics]
        if missing:
            return self._rejected(rule, topic, ["missing:" + ",".join(missing)])
        requires_any = set(rule.get("requires_any", []))
        if requires_any and not requires_any & semantics:
            return self._rejected(rule, topic, ["missing_any"])
        forbidden = set(rule.get("forbids", [])) & semantics
        if forbidden:
            return self._rejected(rule, topic, ["forbidden:" + ",".join(sorted(forbidden))])
        negative = set(rule.get("negative_contexts", [])) & contexts
        if negative:
            return self._rejected(rule, topic, ["negative_context:" + ",".join(sorted(negative))])
        positive = set(rule.get("positive_contexts", []))
        if positive and not positive & contexts:
            return self._rejected(rule, topic, ["positive_context_absent"])
        resolved_topic = rule.get("topic") or topic
        if rule.get("requires_topic") and not resolved_topic:
            return self._rejected(rule, topic, ["topic_absent"])
        if rule.get("uses_context_topic") and not resolved_topic:
            return self._rejected(rule, topic, ["context_topic_absent"])

        score = float(rule.get("weight", 0.5))
        for semantic, boost in rule.get("semantic_boosts", {}).items():
            if semantic in semantics:
                score += float(boost)
                reasons.append("semantic:" + semantic)
        for context, boost in rule.get("context_boosts", {}).items():
            if context in contexts:
                score += float(boost)
                reasons.append("context:" + context)
        reasons.extend("requires:" + item for item in rule.get("requires", []))
        reasons.extend(
            "requires_any:" + item
            for item in sorted(requires_any & semantics)
        )
        reasons.extend(
            "positive_context:" + item
            for item in sorted(positive & contexts)
        )
        return RuleCandidate(
            rule["id"],
            rule["intent"],
            resolved_topic,
            round(min(0.99, score), 4),
            True,
            reasons,
        )

    @staticmethod
    def _rejected(
        rule: Dict[str, Any], topic: Optional[str], reasons: List[str]
    ) -> RuleCandidate:
        return RuleCandidate(
            rule["id"], rule["intent"], rule.get("topic") or topic, 0.0, False, reasons
        )

    def _priority(self, rule_id: str) -> int:
        for rule in self.rules:
            if rule["id"] == rule_id:
                return int(rule.get("priority", 0))
        return 0
