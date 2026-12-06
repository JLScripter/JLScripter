"""Bounded HTTPS/loopback transport; no redirects, tools or shell execution."""

from __future__ import annotations

import asyncio
import httpx
import json
import re
import ssl
import threading
import time
from email.utils import parsedate_to_datetime
from contextlib import contextmanager
from urllib.parse import urlsplit

from .types import Generation, ProviderError, StreamEvent

ERRORS = {
    402: "Créditos ou plano do provedor esgotados (402).",
    401: "Chave API inválida ou ausente (401). Use jls ai login.",
    403: "A conta não tem acesso a esse modelo (403).",
    404: "Modelo ou endpoint não encontrado (404). Confira jls ai models.",
    405: "O serviço não aceita essa rota (405).",
    429: "Limite do provedor atingido (429). Aguarde e tente novamente.",
}
MODEL = re.compile(r"[a-zA-Z0-9._:/-]{1,130}\Z")


class _Response:
    """Bounded synchronous facade over an async byte stream."""
    def __init__(self, response, run):
        self.status = response.status_code
        self.headers = response.headers
        self._iterator = response.aiter_bytes().__aiter__()
        self._run = run
        self._buffer = bytearray()
        self._eof = False

    def getheader(self, name, default=None):
        return self.headers.get(name, default)

    def _fill(self):
        try:
            self._buffer.extend(self._run(self._iterator.__anext__()))
        except StopAsyncIteration:
            self._eof = True

    def read(self, limit):
        while len(self._buffer) < limit and not self._eof:
            self._fill()
        result = bytes(self._buffer[:limit])
        del self._buffer[:limit]
        return result

    def readline(self, limit):
        while True:
            end = self._buffer.find(b"\n", 0, limit)
            if end >= 0:
                return self.read(end + 1)
            if len(self._buffer) >= limit or self._eof:
                return self.read(limit)
            self._fill()


class HTTPChatProvider:
    def __init__(self, base_url: str, key: str = "", *, openai: bool = False):
        url = urlsplit(base_url)
        if (
            url.username
            or url.password
            or url.query
            or url.fragment
            or url.scheme not in {"https", "http"}
            or not url.hostname
            or not (url.path in {"", "/", "/v1"} or
                    (openai and re.fullmatch(r"(?:/[A-Za-z0-9_-]+)*/v1/?", url.path)))
        ):
            raise ProviderError("Endpoint inválido.", "invalid_endpoint")
        if url.scheme == "http" and url.hostname not in {
            "127.0.0.1",
            "localhost",
            "::1",
        }:
            raise ProviderError(
                "HTTP permitido apenas no loopback local.", "invalid_endpoint"
            )
        if any(ord(c) < 32 for c in key) or len(key) > 500:
            raise ProviderError("Formato de chave API inválido.", "invalid_key")
        self.url, self.key, self.openai = url, key, openai

    @contextmanager
    def _request(self, route, body, timeout, cancel):
        base = self.url.path.rstrip("/")
        if base and base != "/v1":
            route = base + (route[3:] if route.startswith("/v1/") and base.endswith("/v1") else route)
        if cancel.is_set():
            raise ProviderError("Geração interrompida.", "cancelled")
        deadline = time.monotonic() + timeout
        loop = asyncio.new_event_loop()

        def run(awaitable):
            async def guarded():
                task = asyncio.ensure_future(awaitable)
                try:
                    while True:
                        if cancel.is_set():
                            raise ProviderError("Geração interrompida.", "cancelled")
                        left = deadline - time.monotonic()
                        if left <= 0:
                            raise ProviderError("Tempo total esgotado.", "timeout")
                        done, _ = await asyncio.wait({task}, timeout=min(.05, left))
                        if task in done:
                            if cancel.is_set():
                                raise ProviderError("Geração interrompida.", "cancelled")
                            return task.result()
                finally:
                    if not task.done():
                        task.cancel()
                    await asyncio.gather(task, return_exceptions=True)
            return loop.run_until_complete(guarded())

        client = None
        try:
            client = httpx.AsyncClient(verify=ssl.create_default_context(),
                                       trust_env=False, follow_redirects=False,
                                       timeout=httpx.Timeout(timeout))
            headers = {"Accept": "application/json", "Accept-Encoding": "identity"}
            if self.key:
                headers["Authorization"] = "Bearer " + self.key
            url = self.url._replace(path=route).geturl()
            req = client.build_request("POST" if body is not None else "GET",
                                       url, json=body, headers=headers)
            response = run(client.send(req, stream=True))
            yield _Response(response, run), None
        except httpx.TimeoutException:
            raise ProviderError("Tempo de conexão ou leitura esgotado.", "timeout") from None
        except (httpx.HTTPError, OSError, UnicodeError):
            raise ProviderError("Geração interrompida." if cancel.is_set() else
                                "Não foi possível comunicar com o provedor.",
                                "cancelled" if cancel.is_set() else "network") from None
        finally:
            try:
                if client is not None:
                    loop.run_until_complete(client.aclose())
                loop.run_until_complete(loop.shutdown_asyncgens())
            finally:
                loop.close()

    @staticmethod
    def _json(raw):
        try:
            value = json.loads(raw)
            if not isinstance(value, dict):
                raise ValueError()
            return value
        except (ValueError, UnicodeError):
            raise ProviderError(
                "Resposta JSON inválida do provedor.", "invalid_response"
            ) from None

    @staticmethod
    def _error(status):
        return ProviderError(
            ERRORS.get(status, f"Serviço temporariamente indisponível ({status})."),
            f"http_{status}",
        )

    def models(self, timeout=15):
        route = "/v1/models" if self.openai else "/api/tags"
        with self._request(route, None, timeout, threading.Event()) as (response, _):
            if response.status != 200:
                raise self._error(response.status)
            raw = response.read(512 * 1024 + 1)
            if len(raw) > 512 * 1024:
                raise ProviderError("Catálogo de modelos excedeu o limite.")
            doc = self._json(raw)
            rows = doc.get("data", []) if self.openai else doc.get("models", [])
            if not isinstance(rows, list):
                raise ProviderError("Catálogo de modelos inválido.")
            return sorted(
                {
                    name
                    for row in rows[:2000]
                    if isinstance(row, dict)
                    for name in [row.get("id") if self.openai else row.get("name")]
                    if isinstance(name, str) and MODEL.fullmatch(name)
                }
            )

    def stream(self, request: Generation, cancel):
        if not MODEL.fullmatch(request.model):
            raise ProviderError(
                "Configure um modelo real com jls ai model <nome>.", "invalid_model"
            )
        deadline = time.monotonic() + request.timeout
        alternate = self.openai
        retries = 0
        while True:
            if cancel.is_set():
                raise ProviderError("Geração interrompida.", "cancelled")
            left = deadline - time.monotonic()
            if left <= 0:
                raise ProviderError("Tempo total da geração esgotado.", "timeout")
            body = {
                "model": request.model,
                "messages": request.messages,
                "stream": True,
            }
            options = {
                "temperature": request.temperature,
                "num_predict": request.max_tokens,
            }
            if alternate:
                body.update(
                    temperature=request.temperature, max_tokens=request.max_tokens
                )
            else:
                body["options"] = options
                if request.reasoning is not None:body["think"]=request.reasoning
            route = "/v1/chat/completions" if alternate else "/api/chat"
            with self._request(route, body, left, cancel) as (response, connection):
                # Fallback only on an explicit refusal before a generation has started.
                if response.status == 405 and not alternate:
                    alternate = True
                    continue
                if (
                    response.status in {429, 502, 503, 504}
                    and retries < request.retries
                ):
                    retries += 1
                    try:
                        delay = float(response.getheader("Retry-After", "1"))
                    except ValueError:
                        try:
                            delay = max(
                                0,
                                parsedate_to_datetime(
                                    response.getheader("Retry-After")
                                ).timestamp()
                                - time.time(),
                            )
                        except (ValueError, TypeError, OverflowError):
                            delay = 1
                    if not 0 <= delay <= min(10, deadline - time.monotonic()):
                        raise self._error(response.status)
                    if cancel.wait(delay):
                        raise ProviderError("Geração interrompida.", "cancelled")
                    continue
                if response.status != 200:
                    raise self._error(response.status)
                total = 0
                complete = False
                stats = {}
                content_type = response.getheader("Content-Type", "").split(";")[0]
                first_line = None
                if content_type == "application/json":
                    # Ollama Cloud can stream NDJSON while declaring application/json.
                    # Inspect one frame instead of buffering the entire generation.
                    first_line = response.readline(65537)
                    if len(first_line) > 65536:
                        raise ProviderError(
                            "Evento do provedor excedeu 64 KiB.", "response_limit"
                        )
                    try:
                        obj = self._json(first_line)
                    except ProviderError:
                        raw = first_line + response.read(512 * 1024 + 1)
                        if len(raw) > 512 * 1024:
                            raise ProviderError("Resposta excedeu o limite.", "response_limit")
                        obj = self._json(raw)
                    choices = obj.get("choices", [])
                    if not isinstance(choices,list) or (choices and not isinstance(choices[0],dict)):
                        raise ProviderError("Escolhas inválidas do provedor.","invalid_response")
                    full_response = (choices and "message" in choices[0]) or ("message" in obj and obj.get("done") is not False)
                    if not full_response and (obj.get("done") is False or (choices and "delta" in choices[0])):
                        # Hand the already-read first frame to the ordinary stream decoder.
                        obj = None
                    if obj is not None:
                        message = (
                            choices[0].get("message", {})
                            if choices
                            else obj.get("message", {})
                        )
                        if not isinstance(message,dict) or not isinstance(obj.get("usage") or {},dict):
                            raise ProviderError("Resposta ou metadados inválidos do provedor.","invalid_response")
                        text = message.get("content", "")
                        if (
                            not isinstance(text, str)
                            or not text.strip()
                            or len(text) > 128000
                        ):
                            raise ProviderError(
                                "O provedor retornou uma resposta vazia ou extensa demais.",
                                "empty_response",
                            )
                        yield StreamEvent("delta", text)
                        yield StreamEvent("done", stats=obj.get("usage") or {})
                        return
                while True:
                    left = deadline - time.monotonic()
                    if left <= 0:
                        raise ProviderError(
                            "Tempo total da geração esgotado.", "timeout"
                        )
                    if cancel.is_set():
                        raise ProviderError("Geração interrompida.", "cancelled")
                    line = first_line if first_line is not None else response.readline(65537)
                    first_line = None
                    if not line:
                        break
                    if len(line) > 65536:
                        raise ProviderError(
                            "Evento do provedor excedeu 64 KiB.", "response_limit"
                        )
                    line = line.strip()
                    if not line or line.startswith(b":") or line.startswith(b"event:"):
                        continue
                    if line.startswith(b"data:"):
                        line = line[5:].strip()
                    if line == b"[DONE]":
                        complete = True
                        break
                    obj = self._json(line)
                    if obj.get("error"):
                        raise ProviderError(
                            "O provedor interrompeu a geração.", "remote_error"
                        )
                    if alternate:
                        choices = obj.get("choices", [])
                        if not isinstance(choices,list) or (choices and not isinstance(choices[0],dict)):
                            raise ProviderError("Escolhas inválidas do provedor.","invalid_response")
                        choice = choices[0] if choices else {}
                        if not isinstance(choice.get("delta",{}),dict) or not isinstance(obj.get("usage") or {},dict):
                            raise ProviderError("Evento inválido do provedor.","invalid_response")
                        text = choice.get("delta", {}).get("content", "") or ""
                        complete = complete or choice.get("finish_reason") is not None
                        stats = obj.get("usage") or stats
                    else:
                        text = obj.get("message", {}).get("content", "") or ""
                        complete = bool(obj.get("done"))
                        if complete:
                            stats = {
                                key: obj[key]
                                for key in (
                                    "eval_count",
                                    "prompt_eval_count",
                                    "total_duration",
                                )
                                if key in obj
                            }
                    if not isinstance(text, str):
                        raise ProviderError(
                            "Conteúdo inválido do provedor.", "invalid_response"
                        )
                    total += len(text)
                    if total > 128000:
                        raise ProviderError(
                            "Resposta excedeu 128.000 caracteres.", "response_limit"
                        )
                    if text:
                        yield StreamEvent("delta", text)
                    if complete and not alternate:
                        break
                if cancel.is_set():
                    raise ProviderError("Geração interrompida.", "cancelled")
                if time.monotonic() >= deadline:
                    raise ProviderError("Tempo total da geração esgotado.", "timeout")
                if not complete:
                    raise ProviderError(
                        "Conexão encerrada antes de concluir a resposta; não houve reenvio.",
                        "incomplete",
                    )
                if not total:
                    raise ProviderError(
                        "O provedor retornou uma resposta vazia.", "empty_response"
                    )
                yield StreamEvent("done", stats=stats)
                return
