"""Tokenização lexical, mapeamento semântico e relações compostas."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any, Dict, List, Optional

from .matcher import contains_phrase
from .normalizer import NormalizedMessage, Normalizer


@dataclass(frozen=True)
class SemanticToken:
    id: str
    semantic: str
    category: str
    pattern: str
    topic: Optional[str] = None
    subtopic: Optional[str] = None


@dataclass
class SemanticAnalysis:
    lexical_tokens: List[str]
    tokens: List[SemanticToken] = field(default_factory=list)
    relations: List[str] = field(default_factory=list)
    topics: List[str] = field(default_factory=list)
    subtopics: List[str] = field(default_factory=list)

    @property
    def semantics(self) -> set[str]:
        return {token.semantic for token in self.tokens}

    @property
    def token_ids(self) -> List[str]:
        return [token.id for token in self.tokens]

    @property
    def primary_topic(self) -> Optional[str]:
        return self.topics[-1] if self.topics else None

    @property
    def primary_subtopic(self) -> Optional[str]:
        return self.subtopics[-1] if self.subtopics else None


class SemanticMapper:
    def __init__(self, document: Dict[str, Any]):
        self.definitions = document.get("tokens", [])
        self.patterns = [
            (
                definition,
                [
                    Normalizer._fold(pattern)
                    for pattern in definition.get("patterns", [])
                ],
            )
            for definition in self.definitions
        ]

    def analyze(self, message: NormalizedMessage) -> SemanticAnalysis:
        analysis = SemanticAnalysis(lexical_tokens=message.tokens)
        text = message.normalized
        for definition, patterns in self.patterns:
            matched = self._best_pattern(text, patterns)
            if not matched:
                continue
            token = SemanticToken(
                id=definition["id"],
                semantic=definition["semantic"],
                category=definition.get("category", "generic"),
                pattern=matched,
                topic=definition.get("topic"),
                subtopic=definition.get("subtopic"),
            )
            analysis.tokens.append(token)
            if token.topic and token.topic not in analysis.topics:
                analysis.topics.append(token.topic)
            if token.subtopic and token.subtopic not in analysis.subtopics:
                analysis.subtopics.append(token.subtopic)
        analysis.relations = self._relations(analysis.semantics)
        return analysis

    @staticmethod
    def _best_pattern(text: str, patterns: List[str]) -> Optional[str]:
        matches = [pattern for pattern in patterns if contains_phrase(text, pattern)]
        return max(matches, key=len) if matches else None

    @staticmethod
    def _relations(semantics: set[str]) -> List[str]:
        relations: List[str] = []
        if {"ASK_HOW", "CREATE"} <= semantics:
            relations.append("REL001_HOW_CREATE")
        if "ASK_CAUSE" in semantics and (
            "NEGATION" in semantics or "EXECUTION_PROBLEM" in semantics
        ):
            relations.append("REL002_CAUSE_OF_FAILURE")
        if "ASK_PURPOSE" in semantics:
            relations.append("REL003_PURPOSE_OF_TOPIC")
        if "ASK_DIFFERENCE" in semantics:
            relations.append("REL004_COMPARE_TOPICS")
            if len(semantics & {"TOPIC_VA", "TOPIC_LET", "TOPIC_INS"}) >= 2:
                relations.append("REL007_COMPARE_VARIABLE_DECLARATIONS")
        if "REFERENCE" in semantics:
            relations.append("REL005_CONTEXT_REFERENCE")
        if "OTHER_EXAMPLE" in semantics:
            relations.append("REL006_EXAMPLE_CONTINUATION")
        return relations
