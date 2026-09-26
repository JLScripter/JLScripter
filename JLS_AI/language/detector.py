"""Detecção leve do idioma predominante; mensagens mistas são válidas."""

from __future__ import annotations

import re


class LanguageDetector:
    PT = {"como", "criar", "faco", "faço", "meu", "minha", "nao", "não", "entendi", "obrigado", "funcao", "função", "variavel", "variável", "agora", "fala"}
    EN = {"how", "create", "my", "why", "not", "got", "understood", "thanks", "function", "variable", "now", "talk", "explain"}

    def detect(self, text: str, configured: str = "auto") -> str:
        if configured in {"pt-BR", "en-US"}:
            return configured
        words = set(re.findall(r"[a-zA-ZÀ-ÿ]+", text.casefold()))
        pt = len(words & self.PT)
        en = len(words & self.EN)
        return "en-US" if en > pt else "pt-BR"
