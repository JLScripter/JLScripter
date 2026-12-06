"""Shared model orchestration for cloud failover and local GGUF inference."""

import os
import threading
import uuid
from contextlib import nullcontext
from pathlib import Path

from .conversations import Conversations
from .credentials import CredentialStore
from .knowledge import KnowledgeBase
from .provider_settings import ProviderConfig
from .response import AIResponse
from .settings import SettingsManager
from .provider_environment import read_environment
from .provider_environment import env_path
from ..providers.routing import build_chain
from ..providers.gguf import GGUFPool
from ..providers import Generation, HTTPChatProvider, ProviderError, StreamEvent
from ..language.detector import DetectionResult, detect as detect_language
from ..language.prompts import build_system_prompt

# Kept for compatibility with imports that reference the old constant name.
SYSTEM_PROMPT = build_system_prompt(
    DetectionResult(language="jls", confidence=1.0, reason="default"),
    language="pt-BR",
)


class Assistant:
    def __init__(self, settings=None, *, provider=None, knowledge=None):
        self.settings = settings or SettingsManager()
        self.config = ProviderConfig(self.settings)
        self.preferences = self.config.load()
        self.knowledge = knowledge or KnowledgeBase()
        self.directory = self.settings.path.parent / "ai-v2"
        self.credentials = CredentialStore(self.directory / "credentials")
        self._history = None
        self._provider = provider  # dependency injection for isolated tests, never a settings backdoor
        self.last_metadata = {"language": "auto", "confidence": 0.0}
        self._chains = {}
        self._local_pool = GGUFPool()
        self._environment = None
        self._cache_revision = self.cache_revision()

    def cache_revision(self):
        from .settings import ensure_plain_path

        path = self.directory / "cache-revision"
        ensure_plain_path(path)
        return path.read_text(encoding="utf-8")[:64] if path.exists() else ""

    def refresh_cache(self):
        if self._local_pool.lock.locked():
            raise ValueError("Aguarde a geração local antes de liberar o modelo.")
        for chain in self._chains.values():
            chain.close()
        self._chains.clear()
        self._local_pool.active = None
        self.knowledge = KnowledgeBase()
        self._cache_revision = self.cache_revision()

    @property
    def history(self):
        if self._history is None:
            self._history = Conversations(
                self.directory, self.preferences.persist_history
            )
        return self._history

    def close(self):
        for chain in self._chains.values():
            chain.close()
        self._chains.clear()
        if self._history is not None:
            self._history.close()
            self._history = None

    def clear_session(self, session):
        self.history.delete(session)

    def provider(self, role="chat"):
        if self._provider is not None:
            return self._provider
        if self.cache_revision() != self._cache_revision:
            self.refresh_cache()
        values = read_environment(self.settings)
        if values != self._environment and not self._local_pool.lock.locked():
            for chain in self._chains.values():
                chain.close()
            self._chains.clear()
            self._environment = values
        if role not in self._chains:
            self._chains[role] = build_chain(
                values,
                self.preferences,
                self.credentials,
                role,
                local_pool=self._local_pool,
            )
        return self._chains[role]

    def check_ready(self, role="chat"):
        provider = self.provider(role)
        from ..providers.http_chat import MODEL

        if self._provider is not None and not MODEL.fullmatch(self.preferences.model):
            raise ProviderError(
                "Escolha um modelo: jls ai models e jls ai model <nome>.",
                "invalid_model",
            )
        return provider

    def status(self):
        values = read_environment(self.settings)
        by_role = {}
        for role in ("chat", "code", "agent"):
            by_role[role] = []
            try:
                chain = self.provider(role)
                by_role[role] = [
                    {"provider": c.name, "model": c.model}
                    for c in getattr(chain, "candidates", [])
                ]
            except ProviderError as error:
                if error.code not in {"missing_key", "invalid_model"}:
                    raise
        active_role = self.settings.get("default_role")
        active = by_role.get(active_role, by_role["chat"])
        return {
            "provider": "provider-chain",
            "model": (
                active[0]["model"]
                if active
                else self.preferences.model
            ),
            "key_configured": bool(
                values.get("OLLAMA_API_KEY")
                or values.get("JLS_AI_PRIMARY_API_KEY")
                or self.credentials.get("ollama-cloud")
            ),
            "connection": "not_tested",
            "permissions": self.settings.get("read_file"),
            "env_file": str(env_path(self.settings)),
            "configured": active,
            "configured_by_role": by_role,
            "roles": ["chat", "code", "agent"],
            "default_role": self.settings.get("default_role"),
            "default_language": self.settings.get("default_language"),
            "code_block_lang": self.settings.get("code_block_lang"),
            "languages_supported": [
                "jls",
                "javascript",
                "typescript",
                "python",
                "cpp",
                "html",
                "css",
                "jsx",
            ],
        }

    def models(self):
        if self._provider is not None:
            return self._provider.models()
        chain = build_chain(
            read_environment(self.settings),
            self.preferences,
            self.credentials,
            catalog=True,
        )
        try:
            return chain.models()
        finally:
            chain.close()

    def _messages(self, message, history, *, detection=None):
        import json

        detection = detection or detect_language(message)
        system = build_system_prompt(
            detection,
            language=self.settings.language if self.settings.language != "auto" else "pt-BR",
            response_style=self.preferences.response_style,
            include_examples=self.settings.get("include_examples"),
            include_warnings=self.settings.get("include_warnings"),
            instructions=self.preferences.instructions,
        )
        system += "\nReferências selecionadas:\n" + json.dumps(
            self.knowledge.retrieve(message) if detection.language in {"jls", "auto"} else [], ensure_ascii=False
        )
        budget = self.preferences.context_chars - len(system) - len(message)
        if budget < 0:
            raise ValueError(
                "Mensagem e documentação excedem o limite de contexto. Reduza o trecho."
            )
        pairs = []
        for i in range(0, len(history) - 1, 2):
            a, b = history[i : i + 2]
            if (
                a["role"] == "user"
                and b["role"] == "assistant"
                and not b.get("partial")
            ):
                pairs.append((a, b))
        selected = []
        for pair in reversed(pairs[-self.preferences.history_turns :]):
            size = sum(len(m["content"]) for m in pair)
            if size > budget:
                break
            selected[0:0] = [{"role": m["role"], "content": m["content"]} for m in pair]
            budget -= size
        return [
            {"role": "system", "content": system},
            *selected,
            {"role": "user", "content": message},
        ]

    def stream(
        self,
        message,
        *,
        session=None,
        approved=False,
        cancel=None,
        history_override=None,
        role="chat",
        record_history=True,
        language=None,
        filename=None,
        **unused
    ):
        if not isinstance(message, str) or not message.strip() or len(message) > 18000:
            raise ValueError("Envie uma mensagem de 1 a 18.000 caracteres.")
        if role not in {"chat", "code", "agent"}:
            raise ValueError("Papel de modelo inválido.")
        if language not in (None, "auto") and language not in {
            "jls",
            "javascript",
            "typescript",
            "python",
            "cpp",
            "html",
            "css",
            "jsx",
        }:
            raise ValueError("Linguagem alvo desconhecida.")
        if language is None:
            language = self.settings.get("default_language")
            explicit_language = False
        else:
            explicit_language = language != "auto"
        if filename:
            detection = detect_language(message, filename=filename)
        else:
            detection = detect_language(message)
        if language not in (None, "auto") and (explicit_language or detection.confidence < 0.6):
            detection = DetectionResult(
                language=language,
                confidence=max(detection.confidence, 0.7),
                scores=detection.scores,
                reason="override:" + (detection.reason or "auto"),
            )
        self.last_metadata["language"] = detection.language
        self.last_metadata["confidence"] = detection.confidence
        provider = self.check_ready(role)
        if approved is not True:
            raise ProviderError(
                "Autorize o envio aos provedores configurados antes de transmitir a mensagem.",
                "approval_required",
            )
        if unused.get("context"):
            raise ProviderError(
                "Contexto local exige autorização separada para transmissão.",
                "approval_required",
            )
        session = (
            session or os.environ.get("JLS_AI_CONVERSATION_ID") or uuid.uuid4().hex
        )
        if not isinstance(session, str) or not 1 <= len(session) <= 120:
            raise ValueError("Sessão inválida.")
        cancel = cancel or threading.Event()
        with self.history.generation(session) if record_history else nullcontext():
            history = (
                (self.history.get(session) if record_history else [])
                if history_override is None
                else list(Conversations.validate_messages(history_override))
            )
            if len(history) >= 118:
                raise ValueError(
                    "Limite da conversa atingido; inicie uma nova conversa."
                )
            request = Generation(
                self.preferences.model,
                self._messages(message, history, detection=detection),
                self.preferences.temperature,
                self.preferences.max_tokens,
                self.preferences.timeout,
                self.preferences.retries,
            )
            if role == "chat" and self.preferences.speed == "fast":
                from dataclasses import replace

                request = replace(request, max_tokens=min(request.max_tokens, 512))
            history.extend(
                [
                    {"role": "user", "content": message},
                    {"role": "assistant", "content": "", "partial": True},
                ]
            )
            if record_history:
                self.history.save(session, history)
            text = ""
            complete = False
            self.last_metadata = {
                "provider": (
                    "ollama-cloud" if self._provider is not None else "provider-chain"
                ),
                "model": self.preferences.model,
                "role": role,
                "language": detection.language,
                "confidence": detection.confidence,
            }
            yield StreamEvent("metadata", stats=self.last_metadata)
            try:
                for event in provider.stream(request, cancel):
                    if event.type == "metadata":
                        self.last_metadata.update(event.stats)
                    if event.type == "delta":
                        text += event.content
                    if event.type == "done":
                        complete = True
                        history[-1] = {"role": "assistant", "content": text}
                        self.last_metadata.update(
                            {
                                k: event.stats[k]
                                for k in ("provider", "model", "role")
                                if k in event.stats
                            }
                        )
                        self.last_metadata.update(
                            usage={
                                k: v
                                for k, v in event.stats.items()
                                if k not in {"provider", "model", "role"}
                            }
                        )
                        event = StreamEvent(
                            "done",
                            stats={
                                **event.stats,
                                "provider": self.last_metadata["provider"],
                                "model": self.last_metadata["model"],
                            },
                        )
                    yield event
            finally:
                if not complete:
                    history[-1]["content"] = text
                if record_history:
                    self.history.save(session, history)

    def process(
        self,
        message,
        context=None,
        debug=False,
        *,
        approved=False,
        session=None,
        role="chat",
        language=None,
        filename=None,
    ):
        text = "".join(
            e.content
            for e in self.stream(
                message,
                session=session,
                approved=approved,
                context=context,
                role=role,
                language=language,
                filename=filename,
            )
        )
        return AIResponse(
            text,
            self.last_metadata["provider"],
            self.last_metadata["model"],
            usage=self.last_metadata.get("usage", {}),
        )
