"""Memória pequena de entidades explicitamente mencionadas pelo usuário."""

from __future__ import annotations

import re

from .context import AIContext
from .semantic import SemanticAnalysis


class EntityMemory:
    NAME = re.compile(r"\b(?:meu nome (?:e|é)|my name is)\s+([A-Za-zÀ-ÿ][\wÀ-ÿ-]{1,40})", re.I)
    FILE = re.compile(r"\b([\w.-]+\.jls)\b", re.I)

    def update(self, context: AIContext, raw: str, semantic: SemanticAnalysis) -> None:
        name = self.NAME.search(raw)
        if name:
            context.entidades["user_name"] = name.group(1)
        file = self.FILE.search(raw)
        if file:
            context.entidades["mentioned_file"] = file.group(1)
        if semantic.primary_topic:
            context.entidades["technical_topic"] = semantic.primary_topic
