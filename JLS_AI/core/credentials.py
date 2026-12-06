"""Environment credentials; optional Windows DPAPI storage, never plaintext."""

from __future__ import annotations

import ctypes
import os
from pathlib import Path

from .settings import ensure_plain_path, settings_lock


class CredentialStore:
    def __init__(self, directory: Path):
        self.directory = directory

    def _path(self, provider):
        if provider not in {"ollama-cloud", "openai-compatible"}:
            raise ValueError("Esse provedor não utiliza credenciais persistentes.")
        path = self.directory / (provider + ".dpapi")
        ensure_plain_path(path)
        return path

    @staticmethod
    def _crypt(data: bytes, decrypt=False):
        if os.name != "nt":
            raise ValueError(
                "Neste sistema use OLLAMA_API_KEY/JLS_AI_API_KEY no ambiente; não gravamos segredo em texto."
            )

        class Blob(ctypes.Structure):
            _fields_ = [
                ("length", ctypes.c_ulong),
                ("data", ctypes.POINTER(ctypes.c_ubyte)),
            ]

        buffer = ctypes.create_string_buffer(data)
        source = Blob(len(data), ctypes.cast(buffer, ctypes.POINTER(ctypes.c_ubyte)))
        target = Blob()
        api = (
            ctypes.windll.crypt32.CryptUnprotectData
            if decrypt
            else ctypes.windll.crypt32.CryptProtectData
        )
        if not api(
            ctypes.byref(source), None, None, None, None, 1, ctypes.byref(target)
        ):
            raise ValueError(
                "Não foi possível acessar a credencial protegida deste usuário Windows."
            )
        try:
            return ctypes.string_at(target.data, target.length)
        finally:
            ctypes.windll.kernel32.LocalFree(ctypes.cast(target.data, ctypes.c_void_p))

    def get(self, provider):
        env = "OLLAMA_API_KEY" if provider == "ollama-cloud" else "JLS_AI_API_KEY"
        if os.environ.get(env):
            return os.environ[env]
        path = self._path(provider)
        if not path.exists():
            return ""
        if path.stat().st_size > 8192:
            raise ValueError("Credencial protegida inválida.")
        return self._crypt(path.read_bytes(), decrypt=True).decode("utf-8")

    def put(self, provider, secret):
        if (
            not isinstance(secret, str)
            or not 1 <= len(secret) <= 500
            or any(ord(c) < 33 for c in secret)
        ):
            raise ValueError("Chave API inválida.")
        data = self._crypt(secret.encode("utf-8"))
        path = self._path(provider)
        with settings_lock(path):
            # atomic_write is text only; replace a private temporary binary file.
            import tempfile

            fd, temporary = tempfile.mkstemp(dir=path.parent)
            try:
                with os.fdopen(fd, "wb") as stream:
                    stream.write(data)
                os.replace(temporary, path)
            finally:
                Path(temporary).unlink(missing_ok=True)

    def delete(self, provider):
        path = self._path(provider)
        with settings_lock(path):
            path.unlink(missing_ok=True)
