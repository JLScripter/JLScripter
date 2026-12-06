"""Ordered model failover shared by chat, code and agent tasks."""

import time
from dataclasses import dataclass, replace
from urllib.parse import urlsplit

from .http_chat import HTTPChatProvider, MODEL
from .gguf import GGUFProvider
from .types import ProviderError, StreamEvent
from ..core.provider_environment import resolve_file

RECOVERABLE = {
    "http_401",
    "http_402",
    "http_403",
    "http_404",
    "http_405",
    "http_408",
    "http_429",
    "http_500",
    "http_502",
    "http_503",
    "http_504",
    "network",
    "timeout",
    "local_unavailable",
}
ROLES = {"chat", "code", "agent"}


@dataclass
class Candidate:
    name: str
    model: str
    provider: object


class ProviderChain:
    def __init__(self, candidates, role="chat", speed="fast"):
        self.candidates = candidates
        self.role = role
        self.cooldowns = {}
        self.speed = speed

    def close(self):
        for candidate in self.candidates:
            close = getattr(candidate.provider, "close", None)
            if close:
                close()

    def models(self, timeout=15):
        # A catalog query is explicit; it does not consume a generation or load a GGUF.
        remote = [
            c for c in self.candidates if isinstance(c.provider, HTTPChatProvider)
        ]
        for index, candidate in enumerate(remote):
            try:
                return candidate.provider.models(timeout=timeout / max(1, len(remote)))
            except ProviderError as error:
                if error.code not in RECOVERABLE or index == len(remote) - 1:
                    raise
        return [c.model for c in self.candidates]

    def stream(self, request, cancel):
        deadline = time.monotonic() + request.timeout
        failures = [
            {"provider": c.name, "code": self.cooldowns[c.name][1]}
            for c in self.candidates
            if self.cooldowns.get(c.name, (0, ""))[0] > time.monotonic()
        ]
        candidates = [
            c
            for c in self.candidates
            if self.cooldowns.get(c.name, (0, ""))[0] <= time.monotonic()
        ]
        if not candidates:
            raise ProviderError(
                "Provedores em pausa após falhas recentes. Aguarde até 60 segundos ou reinicie a sessão após corrigir o .env.",
                "provider_cooldown",
            )
        for index, candidate in enumerate(candidates):
            if cancel.is_set():
                raise ProviderError("Geração interrompida.", "cancelled")
            left = deadline - time.monotonic()
            if left <= 0:
                raise ProviderError(
                    "Tempo total da cadeia de provedores esgotado.", "timeout"
                )
            # Reserve time for later providers instead of spending the whole budget on the first.
            budget = left / (len(candidates) - index)
            started = False
            yield StreamEvent(
                "metadata",
                stats={
                    "provider": candidate.name,
                    "model": candidate.model,
                    "role": self.role,
                    "fallback": bool(failures),
                    "failed_providers": list(failures),
                },
            )
            try:
                reasoning = (
                    {"fast": "low", "balanced": "medium", "quality": "high"}[self.speed]
                    if candidate.model.startswith("gpt-oss")
                    else None
                )
                for event in candidate.provider.stream(
                    replace(
                        request,
                        model=candidate.model,
                        timeout=budget,
                        reasoning=reasoning,
                    ),
                    cancel,
                ):
                    if event.type == "delta" and event.content:
                        started = True
                    if event.type == "done":
                        event = StreamEvent(
                            "done",
                            stats={
                                **event.stats,
                                "provider": candidate.name,
                                "model": candidate.model,
                                "role": self.role,
                            },
                        )
                    yield event
                return
            except ProviderError as error:
                if error.code in RECOVERABLE:
                    self.cooldowns[candidate.name] = (time.monotonic() + 60, error.code)
                if (
                    started
                    or error.code not in RECOVERABLE
                    or index == len(candidates) - 1
                ):
                    details = failures + [{"provider": candidate.name, "code": error.code}]
                    if error.code == "cancelled":
                        raise
                    summary = ", ".join(f"{item['provider']}:{item['code']}" for item in details)
                    raise ProviderError(f"{error} [Provedores: {summary}]", error.code) from None
                failures.append({"provider": candidate.name, "code": error.code})


def build_chain(
    values, preferences, credentials, role="chat", *, catalog=False, local_pool=None
):
    if role not in ROLES:
        raise ValueError("Papel de modelo inválido.")
    order = [
        name.strip()
        for name in values.get(
            "JLS_AI_PROVIDER_ORDER", "primary,secondary,local"
        ).split(",")
    ]
    if len(set(order)) != len(order) or any(
        name not in {"primary", "secondary", "local"} for name in order
    ):
        raise ValueError(
            "JLS_AI_PROVIDER_ORDER: use primary,secondary,local sem duplicatas."
        )
    candidates = []
    problems = []
    for name in order:
        if name == "local":
            model_path = values.get(
                "JLS_AI_GGUF_" + role.upper() + "_MODEL"
            ) or values.get("JLS_AI_GGUF_CHAT_MODEL")
            if model_path:
                model_path = str(
                    resolve_file(model_path, values.get("JLS_AI_ENV_DIRECTORY", "."))
                )
                executable = values.get("JLS_AI_LLAMA_SERVER") or "llama-server"
                if any(c in executable for c in ("/", "\\")):
                    executable = str(
                        resolve_file(
                            executable, values.get("JLS_AI_ENV_DIRECTORY", ".")
                        )
                    )
                alias = "jls-" + role
                candidates.append(
                    Candidate(
                        "local-gguf",
                        alias,
                        GGUFProvider(executable, model_path, alias, local_pool),
                    )
                )
            continue
        prefix = "JLS_AI_" + name.upper() + "_"
        protocol = values.get(prefix + "PROTOCOL") or (
            "ollama" if name == "primary" else "openai"
        )
        endpoint = values.get(prefix + "ENDPOINT") or (
            "https://ollama.com" if name == "primary" else ""
        )
        # Accept either the service base URL or the documented full chat URL.
        suffix = "/api/chat" if protocol == "ollama" else "/chat/completions"
        if endpoint.rstrip("/").endswith(suffix):
            endpoint = endpoint.rstrip("/")[: -len(suffix)]
        # Never forward the Ollama credential to another host.
        key = values.get(prefix + "API_KEY", "")
        if name == "primary" and endpoint.rstrip("/") == "https://ollama.com":
            key = key or values.get("OLLAMA_API_KEY") or credentials.get("ollama-cloud")
        model = (
            values.get(prefix + role.upper() + "_MODEL")
            or values.get(prefix + "MODEL")
            or (preferences.model if name == "primary" else "")
        )
        if model and any(
            model == v
            for k, v in values.items()
            if v and (k.endswith("_API_KEY") or k == "OLLAMA_API_KEY")
        ):
            raise ProviderError(
                "O campo MODEL deve conter o nome do modelo, não a chave API. Consulte jls ai models.",
                "invalid_model",
            )
        if not key or not endpoint:
            continue
        if not model and not catalog:
            problems.append("invalid_model")
            continue
        if protocol not in {"ollama", "openai"} or (
            model and not MODEL.fullmatch(model)
        ):
            raise ProviderError(
                "Confira protocolo/modelo do provedor " + name + ".", "invalid_model"
            )
        if urlsplit(endpoint).scheme != "https":
            raise ProviderError(
                "APIs remotas exigem HTTPS. GGUF usa somente loopback.",
                "invalid_endpoint",
            )
        provider = HTTPChatProvider(endpoint, key, openai=protocol == "openai")
        display = (
            "ollama-cloud"
            if name == "primary" and urlsplit(endpoint).hostname == "ollama.com"
            else name
        )
        candidates.append(Candidate(display, model, provider))
    if not candidates:
        if problems:
            raise ProviderError(
                "Escolha um modelo: jls ai models e jls ai model <nome>, ou configure o .env.",
                "invalid_model",
            )
        raise ProviderError(
            "Configure as APIs ou o GGUF no .env indicado por jls ai env. Também pode usar jls ai login.",
            "missing_key",
        )
    return ProviderChain(candidates, role, preferences.speed)
