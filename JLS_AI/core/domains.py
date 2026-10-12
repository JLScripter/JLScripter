"""Classificação multi-domínio explicável para suporte técnico."""

from __future__ import annotations

from typing import List

DOMAIN_TERMS = {
    "JLS_LANGUAGE": {
        "variavel",
        "funcao",
        "for",
        "while",
        "switch",
        "retorne",
        "lista",
        "objeto",
    },
    "JLS_LIBRARIES": {"biblioteca", "modulo", "api", "math", "json"},
    "JLS_ERRORS": {"erro", "diagnostico", "jl003", "falha"},
    "JLS_CLI": {
        "comando",
        "executa",
        "compila",
        "testa",
        "versao",
        "run",
        "build",
        "lint",
    },
    "JLS_TERMINAL": {"terminal", "jlshell", "ansi"},
    "JLS_AI_DEVELOPMENT": {"jls ai", "jlai", "assistente"},
    "AI_ENGINE_DESIGN": {"minha ia", "motor de ia", "engine"},
    "TOKENS": {"token", "tokens", "semantic token"},
    "CONTEXT": {"contexto", "contextstack"},
    "MEMORY": {"memoria", "lembra", "entitymemory"},
    "RULES": {"regra", "rules"},
    "SCORING": {"score", "scoring", "confidence", "confianca"},
    "COLORS": {"cor", "cores", "vermelho"},
    "EFFECTS": {"efeito", "digitacao", "spinner", "pensando"},
    "RENDERING": {"renderer", "renderizacao", "ansi"},
    "AGENT": {"agente", "agent"},
}


class DomainClassifier:
    def classify(self, text: str) -> List[str]:
        normalized = text.casefold()
        return [
            domain
            for domain, terms in DOMAIN_TERMS.items()
            if any(term in normalized for term in terms)
        ]
