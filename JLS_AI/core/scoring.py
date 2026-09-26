"""Pontuacao explicavel para intencoes e assuntos."""

from __future__ import annotations

from typing import Any, Dict, List, Tuple

from .matcher import contains_phrase, overlap_ratio, tokens
from .normalizer import NormalizedMessage


def score_intent(
    definition: Dict[str, Any], message: NormalizedMessage
) -> Tuple[float, List[str]]:
    text = message.normalized
    text_tokens = tokens(text)
    score = 0.0
    reasons: List[str] = []

    for pattern in definition.get("patterns", []):
        pattern = pattern.casefold()
        if text == pattern:
            score = max(score, 0.96)
            reasons.append(f"exact:{pattern}")
        elif contains_phrase(text, pattern):
            coverage = len(tokens(pattern)) / max(1, len(text_tokens))
            candidate = 0.54 + min(0.22, coverage * 0.22)
            if candidate > score:
                score = candidate
            reasons.append(f"phrase:{pattern}")
        else:
            ratio = overlap_ratio(text_tokens, tokens(pattern))
            if len(tokens(pattern)) >= 2 and ratio >= 0.66:
                score = max(score, 0.28 + ratio * 0.22)
                reasons.append(f"overlap:{pattern}:{ratio:.2f}")

    keyword_score = 0.0
    for keyword, weight in definition.get("keywords", {}).items():
        if contains_phrase(text, keyword):
            keyword_score += float(weight)
            reasons.append(f"keyword:{keyword}")
    score += min(0.42, keyword_score)

    if message.has_code and definition.get("code_boost"):
        score += float(definition["code_boost"])
        reasons.append("code")
    if (
        message.has_code
        and definition.get("suppress_with_code")
        and not any(reason.startswith("exact:") for reason in reasons)
    ):
        score *= 0.12
        reasons.append("suppressed_by_code")
    score += float(definition.get("priority", 0.0))
    return min(1.0, score), reasons


def score_topic(
    entry: Dict[str, Any], normalized_text: str, code_text: str = ""
) -> Tuple[float, List[str]]:
    natural_tokens = tokens(normalized_text)
    code_tokens = tokens(code_text.casefold())
    score = 0.0
    reasons: List[str] = []
    for keyword in entry.get("keywords", []):
        folded = keyword.casefold()
        # `para` pode ser alias do loop ou apenas a preposicao de
        # "para que serve". Nesse contexto nao pontua como loop.
        if folded == "para" and contains_phrase(normalized_text, "para que"):
            continue
        if contains_phrase(normalized_text, folded):
            score += 0.38 if " " in folded else 0.27
            reasons.append(f"natural:{keyword}")
        elif folded in code_tokens:
            score += 0.18
            reasons.append(f"code:{keyword}")
        elif folded in natural_tokens:
            score += 0.24
            reasons.append(f"token:{keyword}")
    return min(1.0, score), reasons
