"""Validated provider preferences in the existing shared config (never secrets)."""

from __future__ import annotations

import json
import math
from dataclasses import asdict, dataclass, replace

from .settings import SettingsManager, atomic_write, settings_lock


@dataclass(frozen=True)
class ProviderSettings:
    provider: str = "ollama-cloud"
    model: str = ""
    endpoint: str = "https://ollama.com"
    temperature: float = 0.4
    max_tokens: int = 2048
    context_chars: int = 24000
    timeout: float = 120
    retries: int = 1
    persist_history: bool = True
    instructions: str = ""
    history_turns: int = 6
    response_style: str = "short"
    speed: str = "fast"

    def validate(self):
        if self.speed not in {"fast","balanced","quality"}:
            raise ValueError("speed: use fast, balanced ou quality.")
        if self.provider != "ollama-cloud" or self.endpoint != "https://ollama.com":
            raise ValueError("Configure protocolos e endpoints no .env indicado por jls ai env; este campo legado representa apenas o padrão Ollama.")
        for key, low, high in (
            ("temperature", 0, 2),
            ("max_tokens", 64, 8192),
            ("context_chars", 4000, 64000),
            ("timeout", 1, 300),
            ("retries", 0, 2),
            ("history_turns", 1, 12),
        ):
            value = getattr(self, key)
            if (
                type(value) not in (int, float)
                or not math.isfinite(value)
                or not low <= value <= high
            ):
                raise ValueError(f"{key}: use um número de {low} a {high}.")
            if (
                key in {"max_tokens", "context_chars", "retries", "history_turns"}
                and type(value) is not int
            ):
                raise ValueError(f"{key}: use um inteiro.")
        if type(self.persist_history) is not bool:
            raise ValueError("persist_history: use true/false.")
        if self.response_style not in {"short", "detailed", "step-by-step"}:
            raise ValueError("response_style: use short, detailed ou step-by-step.")
        if (
            not isinstance(self.model, str)
            or len(self.model) > 130
            or any(ord(c) < 32 for c in self.model)
        ):
            raise ValueError("Nome de modelo inválido.")
        if not isinstance(self.instructions, str) or len(self.instructions) > 2000:
            raise ValueError("Instruções excedem 2.000 caracteres.")
        from ..providers.http_chat import HTTPChatProvider

        HTTPChatProvider(self.endpoint)
        return self


class ProviderConfig:
    KEY = "aiProvidersV2"

    def __init__(self, settings: SettingsManager):
        self.settings = settings

    def load(self, migrate=True):
        values = self.settings._read_global(self.settings.path)
        obsolete = {"aiProfile","aiContextMemory","aiEntityMemory","aiAvoidRepetition","aiAcknowledge","aiFollowUp","aiRuleInspector"}
        if migrate and obsolete & values.keys():
            with settings_lock(self.settings.path):
                current = self.settings._read_global(self.settings.path)
                for key in obsolete:current.pop(key,None)
                atomic_write(self.settings.path,"".join(f"{k}={v}\n" for k,v in current.items()))
            values = current
        raw = values.get(self.KEY)
        if raw is None:
            return ProviderSettings()
        try:
            doc = json.loads(raw)
            if not isinstance(doc, dict):
                raise ValueError()
            doc.pop("persona", None)
            if doc.get("provider") in {"deterministic", "auto", "ollama-local", "openai-compatible"}:
                doc["provider"] = "ollama-cloud"
                doc["endpoint"] = "https://ollama.com"
                # Persist the provider migration without granting Cloud consent.
                if migrate:
                    with settings_lock(self.settings.path):
                        values = self.settings._read_global(self.settings.path)
                        values[self.KEY] = json.dumps(doc, ensure_ascii=True, separators=(",", ":"))
                        atomic_write(self.settings.path, "".join(f"{k}={v}\n" for k,v in values.items()))
            return ProviderSettings(**doc).validate()
        except (TypeError, ValueError):
            raise ValueError(
                "Configuração de provedores inválida; use jls ai config reset."
            ) from None

    def update(self, **changes):
        with settings_lock(self.settings.path):
            current = replace(self.load(migrate=False), **changes).validate()
            values = self.settings._read_global(self.settings.path)
            values[self.KEY] = json.dumps(
                asdict(current), ensure_ascii=True, separators=(",", ":")
            )
            atomic_write(
                self.settings.path, "".join(f"{k}={v}\n" for k, v in values.items())
            )
        return current

    def reset(self):
        with settings_lock(self.settings.path):
            values = self.settings._read_global(self.settings.path)
            values.pop(self.KEY, None)
            atomic_write(
                self.settings.path, "".join(f"{k}={v}\n" for k, v in values.items())
            )
