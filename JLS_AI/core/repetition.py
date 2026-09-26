"""Escolha de respostas curtas sem repetição imediata."""

from __future__ import annotations

from typing import List, Tuple

from .context import AIContext


class RepetitionController:
    def select(self, prefix: str, choices: List[str], context: AIContext) -> Tuple[str, str]:
        if not choices:
            return "", prefix
        recent = set(context.respostas_recentes)
        indexed = [(f"{prefix}_{index + 1:03d}", text) for index, text in enumerate(choices)]
        selected = next((item for item in indexed if item[0] not in recent), indexed[0])
        context.respostas_recentes.append(selected[0])
        context.respostas_recentes = context.respostas_recentes[-20:]
        return selected[1], selected[0]
