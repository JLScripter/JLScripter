"""Convergência de PT-BR/EN para os mesmos tokens semânticos neutros."""

from __future__ import annotations

from dataclasses import dataclass

from ..core.normalizer import NormalizedMessage
from ..core.semantic import SemanticAnalysis, SemanticMapper
from .detector import LanguageDetector


@dataclass(frozen=True)
class LanguageMapping:
    language: str
    semantic: SemanticAnalysis


class LanguageMapper:
    def __init__(self, token_document: dict):
        self.detector = LanguageDetector()
        self.semantic = SemanticMapper(token_document)

    def analyze(self, message: NormalizedMessage, configured: str = "auto") -> LanguageMapping:
        return LanguageMapping(
            language=self.detector.detect(message.natural or message.raw, configured),
            semantic=self.semantic.analyze(message),
        )
