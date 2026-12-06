"""Capture the real runtime while relaying explicit stdin requests separately.

The native owner reads the console. Protocol stdout remains a single JSON
response; ordinary printed text must never be mistaken for an input request.
"""

from __future__ import annotations

import json
import os
import queue
import secrets
import subprocess
import sys
import threading
import time


def native_input(prompt: str, password: bool = False) -> str | None:
    """Ask the native console owner without writing to protocol stdout."""
    token = os.environ.get("JLS_AI_INPUT_TOKEN")
    if not token:
        raise RuntimeError("Native input channel unavailable")
    frame = json.dumps({"prompt": prompt, "password": password}, ensure_ascii=False)
    sys.stderr.write(f"\x1eJLS_INPUT {token} {frame}\n")
    sys.stderr.flush()
    answer = sys.stdin.readline()
    return answer.rstrip("\r\n") if answer else None


def permission_approval(language: str, target: str):
    if not os.environ.get("JLS_AI_INPUT_TOKEN"):
        return None  # API/non-native callers retain explicit permission denial.

    def approve(operation: str) -> bool:
        if language == "en-US":
            prompt = f"Permission {operation}: awaiting approval. Allow once for {target}? [y/N] "
        else:
            prompt = f"Permissão {operation}: aguardando autorização. Autorizar uma vez para {target}? [s/N] "
        response = native_input(prompt)
        return response is not None and response.strip().casefold() in {
            "s",
            "sim",
            "y",
            "yes",
        }

    return approve


def run_runtime(
    args: list[str],
    cwd: str,
    timeout: float | None = 30,
    *,
    max_output: int | None = None,
    process_guard=None,
    environment: dict | None = None,
    on_output=None,
    capture_limit: int | None = None,
) -> subprocess.CompletedProcess:
    parent_token = os.environ.get("JLS_AI_INPUT_TOKEN")
    token = parent_token or secrets.token_hex(16)
    prefix = f"\x1eJLS_INPUT {token} ".encode("ascii")
    env = dict(
        os.environ if environment is None else environment, JLS_EDITOR_INPUT_TOKEN=token
    )
    events: queue.Queue = queue.Queue(maxsize=64)
    stopped = threading.Event()
    process = subprocess.Popen(
        args,
        cwd=cwd,
        env=env,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        bufsize=0,
    )
    guard = None
    if process_guard:
        try:
            guard = process_guard(process)
        except BaseException:
            process.kill()
            process.wait(timeout=3)
            for stream in (process.stdin, process.stdout, process.stderr):
                stream.close()
            raise

    def emit(event):
        while not stopped.is_set():
            try:
                events.put(event, timeout=0.1)
                return
            except queue.Full:
                pass

    def pump(stream, kind):
        try:
            while not stopped.is_set():
                block = os.read(stream.fileno(), 8192)
                if not block:
                    break
                emit((kind, block))
        finally:
            emit((kind, None))

    readers = [
        threading.Thread(target=pump, args=(process.stdout, "stdout"), daemon=True),
        threading.Thread(target=pump, args=(process.stderr, "stderr"), daemon=True),
    ]
    for reader in readers:
        reader.start()
    stdout, stderr = bytearray(), bytearray()
    pending = bytearray()
    streams = 2
    deadline = None if timeout is None else time.monotonic() + timeout

    def append(kind, data):
        target = stdout if kind == "stdout" else stderr
        target.extend(data)
        if capture_limit is not None and len(target) > capture_limit:
            del target[:-capture_limit]
        if on_output and data:
            on_output(kind, bytes(data))

    def answer(frame: bytes):
        request = json.loads(frame.decode("utf8"))
        if (
            not isinstance(request, dict)
            or not isinstance(request.get("prompt"), str)
            or type(request.get("password")) is not bool
        ):
            raise ValueError("InputError: invalid input request")
        if len(request["prompt"].encode("utf8")) > 32768:
            raise ValueError("InputError: input prompt too long")
        began = time.monotonic()
        if parent_token:
            response = native_input(request["prompt"], request["password"])
            response = response + "\n" if response is not None else ""
        else:
            sys.stderr.write(request["prompt"])
            sys.stderr.flush()
            if request["password"] and sys.stdin.isatty():
                import getpass

                response = getpass.getpass("") + "\n"
            else:
                response = sys.stdin.readline()
        elapsed = time.monotonic() - began
        if not response:
            process.stdin.close()  # The native runtime reports EOF explicitly.
        else:
            response = response.rstrip("\r\n")
            if (
                "\0" in response
                or "\r" in response
                or "\n" in response
                or len(response.encode("utf8")) > 32768
            ):
                raise ValueError("InputError: answer must be a single line")
            payload = memoryview((response + "\n").encode("utf8"))
            while payload:
                written = process.stdin.write(payload)
                if not written:
                    raise OSError("InputError: runtime stdin closed")
                payload = payload[written:]
            process.stdin.flush()
        return elapsed

    try:
        while streams:
            if deadline is not None and time.monotonic() >= deadline:
                raise subprocess.TimeoutExpired(args, timeout)
            try:
                kind, block = events.get(timeout=0.05)
            except queue.Empty:
                continue
            if block is None:
                streams -= 1
                continue
            if (
                max_output is not None
                and len(stdout) + len(stderr) + len(pending) + len(block) > max_output
            ):
                raise ValueError(
                    "Limite de saída da execução atingido; processo encerrado."
                )
            if kind == "stdout":
                append("stdout", block)
                continue
            pending.extend(block)
            while pending:
                start = pending.find(prefix)
                if start < 0:
                    keep = min(len(pending), len(prefix) - 1)
                    while keep and not prefix.startswith(pending[-keep:]):
                        keep -= 1
                    visible = len(pending) - keep
                    append("stderr", pending[:visible])
                    del pending[:visible]
                    break
                append("stderr", pending[:start])
                del pending[:start]
                end = pending.find(b"\n")
                if end < 0:
                    if len(pending) > 65536:
                        raise ValueError("InputError: input request too long")
                    break
                frame = bytes(pending[len(prefix) : end])
                del pending[: end + 1]
                elapsed = answer(frame)
                if deadline is not None:
                    deadline += elapsed
        append("stderr", pending)
        code = process.wait(timeout=None if deadline is None else max(0.1, deadline - time.monotonic()))
        return subprocess.CompletedProcess(
            args,
            code,
            stdout.decode("utf8", errors="replace"),
            stderr.decode("utf8", errors="replace"),
        )
    finally:
        stopped.set()
        if process.poll() is None:
            process.kill()
        process.wait(timeout=3)
        for reader in readers:
            reader.join(timeout=1)
        for stream in (process.stdin, process.stdout, process.stderr):
            stream.close()
        if guard:
            guard.close()
