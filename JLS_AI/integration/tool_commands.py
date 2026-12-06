"""Compatibility for explicit dot tools, not a conversational response engine."""

import hashlib
import json
import os
import shlex
from pathlib import Path
from ..agent.copilot import Copilot
from ..core.response import AIResponse
from ..core.settings import atomic_write, ensure_plain_path, settings_lock
from .provider_cli import confirm, HELP


def handle(ai, message, session=None):
    parts = shlex.split(message, posix=False)
    command = parts[0].lower().lstrip(".")
    args = [p.strip("\"'") for p in parts[1:]]
    session = session or os.environ.get("JLS_AI_CONVERSATION_ID", "cli")
    token = hashlib.sha256((ai.settings.workspace_id + session).encode()).hexdigest()[
        :24
    ]
    state = ai.directory / "tools" / (token + ".json")
    ensure_plain_path(state)
    active = (
        json.loads(state.read_text(encoding="utf-8")).get("file")
        if state.exists()
        else None
    )
    copilot = Copilot(ai)
    approve = lambda operation: confirm("Autorizar " + operation + " neste workspace?")
    success = True
    if command in {"help", "ajuda"}:
        text = HELP
    elif command in {"status", "estado"}:
        text = json.dumps(
            ai.status(),
            ensure_ascii=False,
        )
    elif command in {"clear", "limpar"}:
        if not confirm("Limpar esta conversa?"):
            raise PermissionError("Limpeza cancelada.")
        ai.clear_session(session)
        text = "Histórico desta conversa removido."
    elif command == "history":
        text = json.dumps(ai.history.list(), ensure_ascii=False)
    elif command == "open":
        if len(args) != 1:
            raise ValueError("Uso: .open <arquivo.jls>")
        path, _ = copilot.read(args[0], approve)
        with settings_lock(state):
            atomic_write(state, json.dumps({"file": str(path)}, ensure_ascii=False))
        text = str(path)
    elif command in {"run", "check", "code", "explain", "fix"}:
        filename = args[0] if args else active
        if not filename:
            raise ValueError("Informe um .jls ou use .open antes.")
        if command == "run":
            result = copilot.run(filename, approve)
            text = result.stdout + result.stderr
            success = result.returncode == 0
            if confirm(
                "Enviar esta saída aos provedores configurados (API principal, segunda API e GGUF local) para explicação?"
            ):
                text += (
                    "\n"
                    + copilot.explain_result(
                        result, cloud_approved=True, session=session
                    ).text
                )
        elif command == "check":
            text, result = copilot.check(filename, approve)
            success = result.official_validation is True
        elif command == "code":
            _, text = copilot.read(filename, approve)
        else:
            if not confirm(
                "Transmitir o conteúdo e diagnósticos deste .jls aos provedores configurados (API principal, segunda API e GGUF local)?"
            ):
                raise PermissionError("Transmissão cancelada.")
            if command == "explain":
                text = copilot.explain(
                    filename, approve, cloud_approved=True, session=session
                ).text
            else:
                proposal = copilot.fix(
                    filename, approve, cloud_approved=True, session=session
                )
                text = proposal[
                    "diff"
                ]  # proposal only; applying requires the interactive diff confirmation
    else:
        raise ValueError(
            "Ferramenta desconhecida. Use .help; nenhuma ação foi executada."
        )
    return AIResponse(text, "", "", command_id=command.upper(), command_success=success)
