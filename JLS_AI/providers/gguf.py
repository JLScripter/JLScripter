"""Lazy, owned llama.cpp subprocess; no download, shell command or public listener."""

import os
import secrets
import shutil
import socket
import subprocess
import time
import threading
from contextlib import contextmanager, nullcontext
from pathlib import Path

from .http_chat import HTTPChatProvider
from .types import ProviderError


class GGUFPool:
    """At most one loaded local model per assistant, even across different task roles."""

    def __init__(self):
        self.lock = threading.Lock()
        self.active = None

    @contextmanager
    def lease(self, provider, cancel):
        while not self.lock.acquire(timeout=0.1):
            if cancel.is_set():
                raise ProviderError("Geração interrompida.", "cancelled")
        try:
            if self.active is not provider:
                if self.active:
                    self.active.close()
                self.active = provider
            yield
        finally:
            self.lock.release()


class GGUFProvider:
    def __init__(self, executable, model, alias, pool=None):
        self.executable, self.model, self.alias = executable, Path(model), alias
        self.process = None
        self.client = None
        self.pool = pool

    def close(self):
        if self.process and self.process.poll() is None:
            self.process.terminate()
            try:
                self.process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait(timeout=3)
        self.process = None
        self.client = None

    def _start(self, cancel, timeout):
        if self.client and self.process.poll() is None:
            return
        executable = (
            shutil.which(self.executable)
            if not Path(self.executable).is_absolute()
            else self.executable
        )
        if not executable or not Path(executable).is_file():
            raise ProviderError(
                "Configure JLS_AI_LLAMA_SERVER com o executável llama-server.",
                "local_unavailable",
            )
        if (
            not self.model.is_absolute()
            or self.model.suffix.lower() != ".gguf"
            or not self.model.is_file()
        ):
            raise ProviderError(
                "Configure um arquivo GGUF local existente e com caminho absoluto.",
                "local_unavailable",
            )
        with self.model.open("rb") as file:
            if file.read(4) != b"GGUF":
                raise ProviderError(
                    "O arquivo selecionado não possui cabeçalho GGUF.", "invalid_model"
                )
        with socket.socket() as reservation:
            reservation.bind(("127.0.0.1", 0))
            port = reservation.getsockname()[1]
        key = secrets.token_urlsafe(32)
        env = {
            k: v
            for k, v in os.environ.items()
            if not any(s in k.upper() for s in ("KEY", "TOKEN", "SECRET", "PASSWORD"))
        }
        # Disable inherited llama-server options; only these explicit flags define the listener/model.
        env = {k: v for k, v in env.items() if not k.startswith("LLAMA_")}
        args = [
            str(executable),
            "-m",
            str(self.model),
            "--alias",
            self.alias,
            "--host",
            "127.0.0.1",
            "--port",
            str(port),
            "--api-key",
            key,
            "--ctx-size",
            "8192",
            "--parallel",
            "1",
        ]
        self.process = subprocess.Popen(
            args,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            env=env,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        self.client = HTTPChatProvider(f"http://127.0.0.1:{port}", key, openai=True)
        deadline = time.monotonic() + min(90, timeout)
        try:
            while time.monotonic() < deadline:
                if cancel.is_set():
                    raise ProviderError("Geração interrompida.", "cancelled")
                if self.process.poll() is not None:
                    raise ProviderError(
                        "llama-server encerrou ao carregar o GGUF. Confira compatibilidade e memória disponível.",
                        "local_unavailable",
                    )
                try:
                    if self.alias in self.client.models(
                        timeout=min(1, max(0.1, deadline - time.monotonic()))
                    ):
                        return
                except ProviderError:
                    pass
                cancel.wait(0.15)
            raise ProviderError("Tempo esgotado ao carregar o GGUF local.", "timeout")
        except BaseException:
            self.close()
            raise

    def stream(self, request, cancel):
        with self.pool.lease(self, cancel) if self.pool else nullcontext():
            yield from self._generate(request, cancel)

    def _generate(self, request, cancel):
        from dataclasses import replace

        start = time.monotonic()
        self._start(cancel, request.timeout)
        left = request.timeout - (time.monotonic() - start)
        if left <= 0:
            raise ProviderError("Tempo total da geração esgotado.", "timeout")
        yield from self.client.stream(replace(request, timeout=left), cancel)
