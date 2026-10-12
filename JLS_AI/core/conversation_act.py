"""Reconhecimento de atos de conversa antes da herança de tópico."""

from __future__ import annotations

import json
import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import List, Optional

from .matcher import contains_phrase
from .normalizer import Normalizer
from .semantic import SemanticAnalysis


@dataclass(frozen=True)
class ConversationAct:
    primary: Optional[str]
    acts: List[str] = field(default_factory=list)
    confidence: float = 0.0
    pure: bool = False
    matched_patterns: List[str] = field(default_factory=list)


class ConversationActDetector:
    TECHNICAL_SEMANTICS = {
        "ASK_HOW",
        "ASK_CAUSE",
        "ASK_PURPOSE",
        "ASK_DEFINITION",
        "ASK_DIFFERENCE",
        "CREATE",
        "USE",
        "EXPLAIN",
        "FIX",
        "FORMAT",
        "ANALYZE",
        "OTHER_EXAMPLE",
        "EXAMPLE",
        "RETURN_VALUE",
        "ERROR_SIGNAL",
        "EXECUTION_PROBLEM",
    }

    def __init__(self, path: Path | None = None):
        source = (
            path
            or Path(__file__).resolve().parents[1] / "data" / "conversation_acts.json"
        )
        self.definitions = json.loads(source.read_text(encoding="utf-8"))["acts"]
        self.patterns = [
            (
                definition,
                [Normalizer._fold(pattern) for pattern in definition["patterns"]],
            )
            for definition in self.definitions
        ]

    def detect(
        self, normalized_text: str, semantic: SemanticAnalysis
    ) -> ConversationAct:
        text = normalized_text.strip()
        matches: list[tuple[int, str, str]] = []
        for definition, patterns in self.patterns:
            for pattern in patterns:
                if contains_phrase(text, pattern):
                    matches.append(
                        (int(definition.get("priority", 0)), definition["id"], pattern)
                    )
                    break
        if not matches:
            return ConversationAct(None)
        matches.sort(key=lambda item: (-item[0], -len(item[2]), item[1]))
        acts = list(dict.fromkeys(item[1] for item in matches))
        matched = [item[2] for item in matches]
        remainder = text
        for pattern in sorted(matched, key=len, reverse=True):
            remainder = re.sub(
                r"(?<!\w)" + re.escape(pattern) + r"(?!\w)", " ", remainder
            )
        remainder = re.sub(
            r"\b(?:mas|e|entao|então|agora|so|só|please|then|but|and|now)\b|[^\w]+",
            " ",
            remainder,
        ).strip()
        technical = bool(semantic.semantics & self.TECHNICAL_SEMANTICS)
        topic_present = any(token.category == "topic" for token in semantic.tokens)
        pure = not technical and not topic_present and not remainder
        confidence = 0.97 if pure else 0.88
        return ConversationAct(acts[0], acts, confidence, pure, matched)
