"""Seleciona exemplos por assunto sem repetir antes de esgotar o conjunto."""

from __future__ import annotations

from collections import defaultdict
from typing import Any, Dict, Iterable, List, Optional

from .context import AIContext


class ExampleSelector:
    def __init__(self, examples: Iterable[Dict[str, Any]], max_recent: int = 50):
        self.max_recent = max_recent
        self.by_topic: Dict[str, List[Dict[str, Any]]] = defaultdict(list)
        for example in examples:
            self.by_topic[str(example.get("topic", ""))].append(example)
        for values in self.by_topic.values():
            values.sort(key=lambda item: (int(item.get("rank", 100)), item["id"]))

    def select(
        self,
        topic: Optional[str],
        subtopic: Optional[str],
        intent: str,
        context: AIContext,
    ) -> Optional[Dict[str, Any]]:
        candidates = list(self.by_topic.get(topic or "", []))
        if subtopic:
            narrowed = [
                item for item in candidates if item.get("concept") == subtopic
            ]
            if narrowed:
                candidates = narrowed
        intent_matches = [
            item
            for item in candidates
            if not item.get("intents") or intent in item.get("intents", [])
        ]
        if intent_matches:
            candidates = intent_matches
        if not candidates:
            return None

        used = set(context.exemplos_usados)
        available = [item for item in candidates if item["id"] not in used]
        if not available:
            candidate_ids = {item["id"] for item in candidates}
            context.exemplos_usados = [
                item for item in context.exemplos_usados if item not in candidate_ids
            ]
            available = candidates
        selected = available[0]
        context.exemplos_usados.append(selected["id"])
        context.exemplos_usados = context.exemplos_usados[-self.max_recent :]
        return selected
