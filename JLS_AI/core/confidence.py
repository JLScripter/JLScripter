"""Politica centralizada de confianca do motor."""

from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class ConfidencePolicy:
    """Converte pontuacao numerica em um nivel estavel e auditavel."""

    high: float = 0.78
    medium: float = 0.50

    def level(self, score: float) -> str:
        if score >= self.high:
            return "alta"
        if score >= self.medium:
            return "media"
        return "baixa"

    def should_answer(self, score: float) -> bool:
        return score >= self.medium

    @staticmethod
    def clamp(score: float) -> float:
        return round(max(0.0, min(1.0, score)), 4)
