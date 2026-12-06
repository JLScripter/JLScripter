"""User-owned .env configuration. No shell evaluation, interpolation or project lookup."""

import os
import re
import json
from pathlib import Path

from .settings import ensure_plain_path, atomic_write, settings_lock


def env_path(settings):
    configured = os.environ.get("JLS_AI_ENV_FILE")
    location = settings.path.parent / "ai-v2" / "env-location.json"
    ensure_plain_path(location)
    if not configured and location.exists():
        if location.stat().st_size > 8192:
            raise ValueError("Localização do .env inválida.")
        try:
            configured = json.loads(location.read_text(encoding="utf-8"))["path"]
        except (ValueError, KeyError, TypeError):
            raise ValueError("Localização do .env inválida.") from None
        if not isinstance(configured, str):
            raise ValueError("Localização do .env inválida.")
    path = (
        Path(configured).expanduser()
        if configured
        else settings.path.parent / "ai-v2" / ".env"
    )
    if not path.is_absolute():
        raise ValueError("JLS_AI_ENV_FILE deve ser um caminho absoluto.")
    ensure_plain_path(path)
    return path


def select_env_file(settings, filename):
    """Explicit file selection, persisted outside projects; never search arbitrary workspaces."""
    path = Path(filename).expanduser().resolve()
    if path.name.endswith((".example", ".sample")):
        raise ValueError(
            "Escolha um .env real; arquivos .example/.sample são modelos públicos."
        )
    ensure_plain_path(path)
    location = settings.path.parent / "ai-v2" / "env-location.json"
    with settings_lock(location):
        atomic_write(location, json.dumps({"path": str(path)}, ensure_ascii=True))
    return path


def update_env_file(settings, changes):
    path = env_path(settings)
    with settings_lock(path):
        text = path.read_text(encoding="utf-8-sig") if path.exists() else ""
        for key, value in changes.items():
            if (
                not re.fullmatch(r"JLS_AI_[A-Z0-9_]+", key)
                or not isinstance(value, str)
                or any(ord(c) < 32 for c in value)
            ):
                raise ValueError("Campo de configuração inválido.")
            if '"' in value:
                raise ValueError("Aspas duplas não são permitidas neste caminho.")
            line = key + '="' + value + '"'
            pattern = r"(?m)^" + re.escape(key) + r"=.*$"
            text = (
                re.sub(pattern, lambda m: line, text)
                if re.search(pattern, text)
                else text.rstrip() + "\n" + line + "\n"
            )
        atomic_write(path, text)


def resolve_file(value, directory):
    """Accept a file path or file: URI, including relative paths beside the selected .env."""
    from urllib.parse import urlsplit, unquote

    value = value.strip().strip('"')
    if value.lower().startswith("file:"):
        url = urlsplit(value)
        if url.netloc not in {"", "localhost"}:
            raise ValueError("Use um arquivo local, não um endereço de rede.")
        value = unquote(url.path)
        if os.name == "nt" and re.match(r"^/[A-Za-z]:", value):
            value = value[1:]
    path = Path(os.path.expandvars(value)).expanduser()
    return path if path.is_absolute() else Path(directory) / path


def read_environment(settings):
    path = env_path(settings)
    values = {}
    if path.exists():
        if path.stat().st_size > 32768:
            raise ValueError("O .env da JLS AI excedeu 32 KiB.")
        for number, raw in enumerate(
            path.read_text(encoding="utf-8-sig").splitlines(), 1
        ):
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            if line.startswith("export "):
                line = line[7:]
            key, sep, value = line.partition("=")
            key, value = key.strip(), value.strip()
            if not sep or not re.fullmatch(r"[A-Z][A-Z0-9_]*", key):
                raise ValueError(f"Linha {number} inválida no .env da JLS AI.")
            if value.startswith(('"', "'")):
                if len(value) < 2 or value[-1] != value[0]:
                    raise ValueError(f"Aspas inválidas na linha {number} do .env.")
                value = value[1:-1]
            else:
                value = value.split(" #", 1)[0].rstrip()
            if any(ord(c) < 32 for c in value):
                raise ValueError(f"Valor inválido na linha {number} do .env.")
            if key.startswith(("JLS_AI_", "OLLAMA_")):
                values[key] = value
    # A stale empty process variable must not hide the key just entered in .env.
    values.update(
        {
            k: v
            for k, v in os.environ.items()
            if v and k.startswith(("JLS_AI_", "OLLAMA_"))
        }
    )
    values["JLS_AI_ENV_DIRECTORY"] = str(path.parent)
    return values
