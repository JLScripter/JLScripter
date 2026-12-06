"""Terminal/worker adapters. Tools are explicit; chat always uses the remote model."""

import getpass
import io
import json
import os
import re
import sys
import threading
import uuid
from dataclasses import asdict, replace
from pathlib import Path

from ..commands import CommandContext, invoke as invoke_command, parse_message
from ..core.assistant import Assistant
from ..core.settings_schema import BY_KEY
from ..providers import ProviderError
from .. import locales
from .runtime_input import native_input
from .stream_markdown import StreamMarkdown

COMMANDS = {
    "chat",
    "agent",
    "exec",
    "cache",
    "memory",
    "help",
    "status",
    "env",
    "gguf",
    "login",
    "logout",
    "provider",
    "models",
    "model",
    "config",
    "settings",
    "doctor",
    "clear",
    "history",
    "worker",
    "copilot-worker",
    "explain",
    "check",
    "fix",
    "run",
    "complete",
    "exit",
}
COMMANDS.add("terminal")
HELP = """JLS AI — APIs + GGUF local
jls ai / jls ai chat         Conversar com o modelo
jls ai terminal arquivo.jls Executar o arquivo escolhido normalmente e manter suporte no terminal
jls ai env                  Criar/localizar seu .env de APIs e GGUF
jls ai env use <arquivo>    Selecionar um .env real, inclusive dentro do projeto
jls ai gguf chat <arquivo>  Usar um arquivo GGUF (também: code, agent, engine)
jls ai login                Inserir sua API Key (entrada oculta)
jls ai logout               Remover a credencial persistida
jls ai models               Consultar catálogo real
jls ai model <nome>         Selecionar modelo
jls ai config [chave valor]  Preferências
jls ai status / doctor      Estado local / teste de catálogo
jls ai explain <arquivo>    Explicação pelo modelo, com consentimento
jls ai check <arquivo>      Diagnóstico oficial local
jls ai fix <arquivo>        Proposta do modelo + diff + confirmação
jls ai run <arquivo>        Execução restrita + explicação opcional pelo modelo
jls ai complete <prefixo>   Completar usando o modelo
jls ai history / clear      Histórico limitado
jls ai agent                Conversar em modo agente; comando proposto exige confirmação
jls ai exec <programa args> Executar um comando explícito, com confirmação
jls ai memory / cache       Consultar memória e cache; use clear para limpar
jls ai history clear        Excluir todo o histórico com confirmação
jls ai config colors on    Cores; speed fast|balanced|quality ajusta a geração
Na conversa: /help, /agent, /exec, /memory, /cache, /config, clear, sair.
Nenhuma resposta conversacional é produzida sem consultar o modelo."""


def confirm(prompt):
    if os.environ.get("JLS_AI_INPUT_TOKEN"):
        reply = native_input(prompt + " [s/N] ")
    elif sys.stdin.isatty():
        reply = input(prompt + " [s/N] ")
    else:
        return False
    return reply is not None and reply.strip().casefold() in {"s", "sim", "y", "yes"}


def ask(ai, message, *, approved=False, session=None):
    ai.check_ready()
    if not approved:
        approved = confirm("Autorizar esta mensagem às APIs configuradas?")
    return ai.process(message, approved=approved, session=session)


def render(text, ai):
    out = io.StringIO()
    r = StreamMarkdown(out, ansi=sys.stdout.isatty() and ai.settings.get("colors"))
    r.feed(text)
    r.finish()
    return out.getvalue().rstrip()


def tool(ai, action, filename, *, session=None):
    from ..agent.copilot import Copilot

    copilot = Copilot(ai)
    path = copilot.workspace.resolve_jls(filename)
    print("Arquivo identificado: " + str(path))
    if not confirm(
        "Autorizar leitura"
        + (" e execução restrita" if action == "run" else "")
        + " deste .jls?"
    ):
        raise PermissionError("Operação cancelada; nada foi executado.")
    approve = lambda operation: True  # this invocation only; workspace deny still wins
    if action == "check":
        text, result = copilot.check(filename, approve)
        print(text)
        return 0 if result.official_validation else 1
    if action == "run":
        result = copilot.run(filename, approve)
        print(
            "Resultado real:\n"
            + result.stdout
            + result.stderr
            + f"\nCódigo de saída: {result.returncode}"
        )
        if confirm(
            "Enviar esta saída real aos provedores configurados (API principal, segunda API e GGUF local) para explicação?"
        ):
            print(
                render(
                    copilot.explain_result(
                        result, cloud_approved=True, session=session
                    ).text,
                    ai,
                )
            )
        return result.returncode
    if not confirm(
        "Transmitir o conteúdo deste arquivo e seus diagnósticos aos provedores configurados (API principal, segunda API e GGUF local)?"
    ):
        raise PermissionError("Transmissão cancelada; nenhum conteúdo enviado.")
    if action == "explain":
        print(
            render(
                copilot.explain(
                    filename, approve, cloud_approved=True, session=session
                ).text,
                ai,
            )
        )
        return 0
    proposal = copilot.fix(filename, approve, cloud_approved=True, session=session)
    print("Proposta do modelo (não aplicada):\n" + proposal["diff"])
    if confirm("Aplicar exatamente este diff ao arquivo?"):
        copilot.apply(proposal, approve)
        print("Diff aplicado e verificado.")
    return 0


def execute_command(ai, argv, *, session=None, planned=False, approved=False):
    from ..agent.commands import CommandAgent
    from .terminal_ui import TerminalUI
    import subprocess

    ui = TerminalUI(ai)
    agent = CommandAgent(ai)
    agent.validate(argv)
    print("\n" + ui.color("Comando proposto" if planned else "Comando", "warning"))
    print(subprocess.list2cmdline(argv))
    ui.notice("Diretório: " + str(agent.root))
    if not confirm("Executar exatamente este comando?"):
        ui.notice("Cancelado. Nenhum comando executado.")
        return
    result = agent.execute(argv, lambda operation: True)
    print()
    print(render(result.stdout + result.stderr, ai))
    ui.notice(
        "Código de saída: " + str(result.returncode),
        "success" if result.returncode == 0 else "error",
    )
    if confirm("Pedir à IA uma análise desta saída?"):
        from ..agent.copilot import Copilot

        print(
            "\n"
            + render(
                Copilot(ai)
                .explain_result(result, cloud_approved=True, session=session)
                .text,
                ai,
            )
            + "\n"
        )


def agent_action(ai, request, *, session=None, approved=False):
    from ..agent.commands import CommandAgent

    plan = CommandAgent(ai).propose(request, approved=approved, session=session)
    print("\n" + render(plan["reason"], ai))
    if plan["argv"]:
        execute_command(
            ai, plan["argv"], session=session, planned=True, approved=approved
        )


def manage(ai, command, values, session=None):
    from ..core.maintenance import Maintenance
    from .terminal_ui import TerminalUI

    ui = TerminalUI(ai)
    maintenance = Maintenance(ai)
    ctx = CommandContext(
        ai=ai,
        session=session or "cli",
        language=ai.settings.language,
    )
    if command in {"cache", "memory"}:
        if not values:
            info = maintenance.info()
            print(
                f"\nConversas: {info['conversations']}\nMensagens: {info['messages']}"
            )
            print(
                "Modelo local na memória: "
                + ("sim" if info["local_model_loaded"] else "não")
            )
            print("Use " + command + " clear para limpar.\n")
            return
        if values != ["clear"]:
            raise ValueError("Uso: " + command + " [clear]")
        if command == "cache":
            ui.notice(maintenance.clear_cache(), "success")
        else:
            if confirm(
                "Limpar o contexto desta conversa?"
                if session
                else "Limpar a memória de TODAS as conversas salvas?"
            ):
                if session:
                    maintenance.clear_current(session)
                else:
                    maintenance.clear_history()
                ui.notice("Memória limpa.", "success")
    elif command == "history" and values == ["clear"]:
        if confirm("Excluir TODAS as conversas salvas?"):
            ui.notice(
                str(maintenance.clear_history()) + " conversas removidas.", "success"
            )
    elif command == "config":
        if values in (["reset"], ["restaurar"]):
            if confirm(
                "Restaurar preferências? Suas chaves e arquivos GGUF serão preservados."
            ):
                ai.config.reset()
                ai.preferences = ai.config.load()
                ai.settings.reset("global", confirmed=True)
                ui.notice("Preferências restauradas.", "success")
            return
        if not values:
            print()
            for key in (
                "default_role",
                "default_language",
                "code_block_lang",
                "include_examples",
                "include_warnings",
                "explain_examples",
                "fix_verification",
                "diagnostics_verbose",
                "copilot_enabled",
                "copilot_debounce",
                "copilot_max_chars",
                "copilot_auto_apply",
                "run_timeout",
            ):
                value = ai.settings.get(key)
                print(f"{key} = {value}")
            print()
            print(
                "config colors on|off\n"
                "config speed fast|balanced|quality\n"
                "config response_style short|detailed|step-by-step\n"
                "config persist_history true|false\n"
                "config default_role chat|code|agent\n"
                "config default_language auto|jls|javascript|typescript|python|cpp|html|css|jsx\n"
                "config code_block_lang auto|jls|javascript|typescript|python|cpp|html|css|tsx\n"
                "config include_examples on|off\n"
                "config include_warnings on|off\n"
                "config explain_examples on|off\n"
                "config fix_verification on|off\n"
                "config diagnostics_verbose on|off\n"
                "config copilot_enabled on|off\n"
                "config copilot_debounce <100..2000>\n"
                "config copilot_max_chars <200..8000>\n"
                "config copilot_auto_apply on|off\n"
                "config run_timeout <1..60>\n"
                "cache clear\nmemory clear\nhistory clear\n"
            )
            return
        if len(values) != 2:
            raise ValueError("Use config opção valor.")
        key, value = values
        key = {
            "cores": "colors",
            "velocidade": "speed",
            "estilo": "response_style",
            "papel": "default_role",
            "idioma_codigo": "default_language",
            "linguagem_codigo": "default_language",
            "bloco_codigo": "code_block_lang",
        }.get(key, key)
        if key == "speed":
            value = {
                "rapido": "fast",
                "rápido": "fast",
                "equilibrado": "balanced",
                "qualidade": "quality",
            }.get(value, value)
        if key == "colors":
            ai.settings.set("colors", value)
        elif key in BY_KEY:
            ai.settings.set(key, value)
        else:
            if key not in asdict(ai.preferences):
                raise ValueError("Opção desconhecida.")
            old = getattr(ai.preferences, key)
            ai.preferences = ai.config.update(
                **{key: json.loads(value) if type(old) in {int, float, bool} else value}
            )
            if key == "persist_history" and ai._history is not None:
                ai._history.close()
                ai._history = None
        ui.notice("Configuração salva.", "success")


def interactive(ai, agent_mode=False):
    from .terminal_ui import TerminalUI
    import shlex

    ai.check_ready()
    session = os.environ.get("JLS_AI_CONVERSATION_ID") or uuid.uuid4().hex
    ui = TerminalUI(ai)
    ui.header()
    consent = confirm("Autorizar mensagens desta sessão às APIs configuradas?")
    if not consent:
        ui.notice("Sessão cancelada.")
        return 0
    if agent_mode:
        ui.notice("Agente ativo. Cada comando exige confirmação.", "warning")
    while True:
        try:
            message = input(ui.color(locales.tr("ui.prompt", language=ai.settings.language)))
            for marker in ("\x1b[200~", "\x1b[201~", "^[[200~", "^[[201~"):
                message = message.replace(marker, "")
            message = message.strip()
        except (EOFError, KeyboardInterrupt):
            print()
            return 0
        if message in {"sair", "exit", "quit", ".exit", ".quit", ".sair"}:
            return 0
        if not message:
            continue
        if message == "/new":
            session = uuid.uuid4().hex
            continue
        if message in {"clear", "/clear", "limpar", "cls"}:
            # Clearing the terminal is distinct from deleting conversation data.
            # /memory clear remains the explicit, confirmed maintenance action.
            ui.clear()
            ui.header()
            continue
        action = re.fullmatch(
            r"/?(execute|executar|run|explique|explain|corrija|fix|check)\s+[\"']?(.+?\.jls)[\"']?",
            message,
            re.I,
        )
        try:
            name = message.lstrip("/").split(maxsplit=1)[0].lower()
            name = {
                "memoria": "memory",
                "historico": "history",
                "configuracoes": "config",
                "agente": "agent",
                "ajuda": "help",
                "idioma": "lang",
                "papel": "role",
            }.get(name, name)
            values = []
            if name in {
                "help",
                "agent",
                "exec",
                "cache",
                "memory",
                "config",
                "history",
                "model",
                "models",
                "lang",
                "role",
                "models",
            }:
                words = shlex.split(message.lstrip("/"), posix=False)
                values = [w.strip("\"'") for w in words[1:]]
            ctx = CommandContext(
                ai=ai,
                session=session,
                language=ai.settings.language,
            )
            parsed = parse_message(message)
            if parsed is not None:
                head, rest = parsed
                # Maintenance commands need the session-aware path below.
                # In particular, memory/history clearing must ask for an
                # explicit confirmation instead of bypassing it through the
                # generic command registry.
                if head.casefold() in {"model", "models", "config", "lang",
                                       "role", "help", "status"}:
                    response = invoke_command(ctx, head, rest)
                    print(render(response.text, ai))
                    continue
            if name == "help":
                print("\n" + HELP + "\n")
                continue
            if name == "agent":
                if not values or values in (["on"], ["off"]):
                    agent_mode = not agent_mode if not values else values == ["on"]
                    ui.notice(
                        "Agente " + ("ativo" if agent_mode else "desativado") + ".",
                        "warning",
                    )
                    continue
                agent_action(ai, " ".join(values), session=session, approved=consent)
                continue
            if name == "exec":
                execute_command(ai, values, session=session)
                continue
            if name in {"cache", "memory", "config"} or (
                name == "history" and values == ["clear"]
            ):
                manage(ai, name, values, session)
                ui = TerminalUI(ai)
                continue
            if message.startswith("."):
                from .tool_commands import handle

                print(render(handle(ai, message, session).text, ai))
                continue
            if action:
                kind = {
                    "execute": "run",
                    "executar": "run",
                    "explique": "explain",
                    "corrija": "fix",
                }.get(action[1].lower(), action[1].lower())
                tool(ai, kind, action[2], session=session)
                continue
            if re.match(r"^(execute|executar|executa|rode)\s+", message, re.I):
                agent_action(ai, message, session=session, approved=consent)
                continue
            if agent_mode:
                agent_action(ai, message, session=session, approved=consent)
            else:
                default_role = ai.settings.get("default_role")
                ui.reply(
                    message,
                    session,
                    consent,
                    role=default_role if default_role in {"chat", "code", "agent"} else "chat",
                )
        except KeyboardInterrupt:
            print("\nGeração interrompida. O JLShell continua aberto.")
        except (ValueError, OSError, RuntimeError) as error:
            ui.notice(str(error), "error")


def worker():
    ai = None
    try:
        raw = sys.stdin.buffer.readline(320001)
        if len(raw) > 320000:
            raise ValueError("Requisição excedeu 320 KiB.")
        data = json.loads(raw)
        if not isinstance(data, dict):
            raise ValueError("Requisição inválida.")
        ai = Assistant()
        if data.get("provider", "ollama-cloud") not in {
            "ollama-cloud",
            "provider-chain",
        }:
            raise ValueError("Use a cadeia de provedores configurada no .env.")
        if data.get("key"):
            key = data["key"]
            if (
                not isinstance(key, str)
                or not 1 <= len(key) <= 500
                or any(ord(c) < 33 for c in key)
            ):
                raise ValueError("Chave inválida.")
            os.environ["OLLAMA_API_KEY"] = key
        ai.preferences = replace(
            ai.preferences,
            **{
                k: data[k]
                for k in (
                    "model",
                    "temperature",
                    "max_tokens",
                    "instructions",
                    "response_style",
                    "history_turns",
                )
                if k in data
            },
        ).validate()
        if "default_role" in data and data["default_role"] in {"chat", "code", "agent"}:
            ai.settings.session_overrides["default_role"] = data["default_role"]
        if "default_language" in data:
            ai.settings.session_overrides["default_language"] = data["default_language"]
        if "code_block_lang" in data:
            ai.settings.session_overrides["code_block_lang"] = data["code_block_lang"]
        op = data.get("operation", "chat")
        if op == "status":
            print(
                json.dumps({"type": "status", "settings": asdict(ai.preferences)}),
                flush=True,
            )
            return 0
        if op == "models":
            print(json.dumps({"type": "models", "models": ai.models()}), flush=True)
            return 0
        if op == "complete":
            from .vscode import VSCodeBridge

            cancel = threading.Event()
            suggestion = VSCodeBridge(ai).suggest(
                data.get("prefix"),
                data.get("suffix", ""),
                language_context=data.get("language_context", ""),
                approved=data.get("approved") is True,
                cancel=cancel,
            )
            print(
                json.dumps({"type": "suggestion", **suggestion}, ensure_ascii=False),
                flush=True,
            )
            return 0
        if op != "chat":
            raise ValueError("Operação desconhecida.")
        cancel = threading.Event()

        def receive_cancel():
            try:
                if os.read(sys.stdin.fileno(), 1024).strip() == b'{"cancel":true}':
                    cancel.set()
            except OSError:
                pass

        threading.Thread(target=receive_cancel, daemon=True).start()
        for event in ai.stream(
            data.get("message"),
            session=data.get("session"),
            approved=data.get("approved") is True,
            history_override=data.get("history"),
            cancel=cancel,
        ):
            value = event.to_dict()
            if event.type == "metadata":
                value["metadata"] = event.stats
            print(json.dumps(value, ensure_ascii=False), flush=True)
        return 0
    except (ValueError, OSError, RuntimeError) as error:
        print(
            json.dumps(
                {
                    "type": "error",
                    "error": str(error),
                    "code": getattr(error, "code", "request_error"),
                },
                ensure_ascii=False,
            ),
            flush=True,
        )
        return 1
    finally:
        if ai:
            ai.close()


def copilot_worker():
    """One owned model process per editor session, cancellable and bounded NDJSON."""
    import queue
    from .vscode import VSCodeBridge

    requests = queue.Queue(maxsize=1)
    state = {"id": None, "cancel": None}
    closed = threading.Event()

    def reader():
        buffer = b""
        try:
            while not closed.is_set():
                chunk = os.read(sys.stdin.fileno(), 4096)
                if not chunk:
                    break
                buffer += chunk
                if len(buffer) > 262144 and b"\n" not in buffer:
                    break
                while b"\n" in buffer:
                    line, buffer = buffer.split(b"\n", 1)
                    try:
                        if len(line) > 262144:
                            closed.set()
                            return
                        data = json.loads(line)
                        if not isinstance(data, dict):
                            continue
                        if data.get("cancel"):
                            if state["id"] == data.get("id") and state["cancel"]:
                                state["cancel"].set()
                            continue
                        if data.get("operation") != "complete":
                            continue
                        event = threading.Event()
                        if state["cancel"]:
                            state["cancel"].set()
                        state.update(id=data.get("id"), cancel=event)
                        # Keep the newest editor revision. Dropping it on a full queue
                        # left the client waiting until timeout while typing quickly.
                        while True:
                            try:
                                requests.put_nowait((data, event))
                                break
                            except queue.Full:
                                try:
                                    replaced = requests.get_nowait()
                                    replaced[1].set()
                                except queue.Empty:
                                    pass
                    except (ValueError, UnicodeError):
                        continue
        finally:
            closed.set()
            if state["cancel"]:
                state["cancel"].set()

    threading.Thread(target=reader, daemon=True).start()
    try:
        ai = Assistant()
    except (ValueError, OSError, RuntimeError) as error:
        closed.set()
        print(
            json.dumps(
                {
                    "type": "error",
                    "id": None,
                    "error": str(error),
                    "code": getattr(error, "code", "configuration_error"),
                },
                ensure_ascii=False,
            ),
            flush=True,
        )
        return 1
    ai.preferences = replace(ai.preferences, timeout=60, max_tokens=512, retries=0)
    bridge = VSCodeBridge(ai)
    try:
        while not closed.is_set():
            try:
                data, cancel = requests.get(timeout=0.1)
            except queue.Empty:
                continue
            identifier = data.get("id")
            try:
                if type(identifier) is not int or identifier < 0:
                    raise ValueError("ID inválido.")
                timeout = data.get("timeout", 60)
                if type(timeout) not in (int, float) or not 5 <= timeout <= 120:
                    raise ValueError("Timeout do Copilot deve ser de 5 a 120 segundos.")
                ai.preferences = replace(ai.preferences, timeout=timeout)
                if cancel.is_set():
                    raise ProviderError("Geração interrompida.", "cancelled")
                suggestion = bridge.suggest(
                    data.get("prefix"),
                    data.get("suffix", ""),
                    language_context=data.get("language_context", ""),
                    target_language="jls",
                    approved=data.get("approved") is True,
                    cancel=cancel,
                )
                response = {"type": "suggestion", "id": identifier, **suggestion, "diagnostics": bridge.last_diagnostics}
            except (ValueError, OSError, RuntimeError) as error:
                response = {
                    "type": "error",
                    "id": identifier,
                    "error": str(error),
                    "code": getattr(error, "code", "request_error"),
                }
            print(json.dumps(response, ensure_ascii=False), flush=True)
    except KeyboardInterrupt:
        return 130
    finally:
        closed.set()
        if state["cancel"]:
            state["cancel"].set()
        ai.close()
    return 0


def run(command, values):
    if command == "terminal":
        if len(values) != 1:
            print("Uso: jls ai terminal <arquivo.jls>", file=sys.stderr)
            return 1
        from .terminal_session import run_terminal_session

        return run_terminal_session(values[0])
    if command == "copilot-worker":
        return copilot_worker()
    if command == "worker":
        return worker()
    if command == "help":
        print(HELP)
        return 0
    if command == "exit":
        return 0
    ai = None
    try:
        ai = Assistant()
        if command == "chat":
            return interactive(ai)
        if command == "agent":
            if not values:
                return interactive(ai, agent_mode=True)
            if not confirm("Autorizar este pedido às APIs configuradas?"):
                raise PermissionError("Pedido cancelado.")
            agent_action(ai, " ".join(values), approved=True)
            return 0
        if command == "exec":
            execute_command(ai, values)
            return 0
        if command in {"cache", "memory"} or (
            command == "history" and values == ["clear"]
        ):
            manage(ai, command, values)
            return 0
        if command in {"explain", "check", "fix", "run"}:
            if len(values) != 1:
                raise ValueError(f"Uso: jls ai {command} <arquivo.jls>")
            return tool(ai, command, values[0])
        if command == "complete":
            from ..agent.copilot import Copilot

            ai.check_ready("code")
            if not confirm(
                "Enviar este prefixo aos provedores configurados (API principal, segunda API e GGUF local) para completar?"
            ):
                raise PermissionError("Transmissão cancelada.")
            from .vscode import VSCodeBridge
            bridge = VSCodeBridge(ai)
            suggestion = bridge.suggest(" ".join(values), approved=True, target_language="jls")
            print(suggestion["text"])
            print(json.dumps(bridge.last_diagnostics, ensure_ascii=False), file=sys.stderr)
        elif command == "login":
            if not sys.stdin.isatty():
                raise ValueError(
                    "Login requer terminal com entrada oculta. Use OLLAMA_API_KEY em automação."
                )
            ai.credentials.put(
                "ollama-cloud", getpass.getpass("Sua API Key (entrada oculta): ")
            )
            print("Credencial protegida com Windows DPAPI.")
        elif command == "logout":
            ai.credentials.delete("ollama-cloud")
            print(
                "Credencial persistida removida. Remova também OLLAMA_API_KEY se a definiu no ambiente."
            )
        elif command == "provider":
            if values:
                ai.config.update(provider=values[0])
            print(
                "Cadeia de modelos configurada no .env: API principal → segunda API → GGUF local."
            )
        elif command == "model":
            if values:
                if len(values) != 1:
                    raise ValueError("Uso: jls ai model <nome-do-modelo>")
                from ..core.provider_environment import (
                    read_environment,
                    update_env_file,
                )
                from ..providers.http_chat import MODEL

                environment = read_environment(ai.settings)
                if not MODEL.fullmatch(values[0]) or any(
                    values[0] == v
                    for k, v in environment.items()
                    if v and k.endswith("API_KEY")
                ):
                    raise ValueError("Informe o nome do modelo, nunca a chave API.")
                ai.config.update(model=values[0])
                update_env_file(ai.settings, {"JLS_AI_PRIMARY_MODEL": values[0]})
            print(ai.status()["model"] or "Configure: jls ai model <nome>")
        elif command in {"models", "doctor"}:
            print(
                "\n".join(ai.models())
                or "Catálogo vazio; configure o nome de modelo autorizado."
            )
            if command == "doctor":
                print("Catálogo consultado. Geração ainda não testada.")
        elif command == "env":
            from ..core.provider_environment import env_path, select_env_file

            if values:
                if len(values) != 2 or values[0] != "use":
                    raise ValueError("Uso: jls ai env [use caminho/.env]")
                select_env_file(ai.settings, values[1])
            path = env_path(ai.settings)
            path.parent.mkdir(parents=True, exist_ok=True)
            try:
                with path.open("x", encoding="utf-8") as file:
                    file.write(
                        (
                            Path(__file__).resolve().parents[1] / ".env.example"
                        ).read_text(encoding="utf-8")
                    )
            except FileExistsError:
                pass
            print(str(path))
            print(
                "Edite esse arquivo para configurar as APIs e os GGUF. Chaves não são exibidas."
            )
        elif command == "gguf":
            from ..core.provider_environment import (
                read_environment,
                env_path,
                resolve_file,
                update_env_file,
            )

            values_env = read_environment(ai.settings)
            if not values:
                for role in ("chat", "code", "agent"):
                    value = values_env.get(
                        "JLS_AI_GGUF_" + role.upper() + "_MODEL"
                    ) or values_env.get("JLS_AI_GGUF_CHAT_MODEL", "")
                    path = (
                        resolve_file(value, env_path(ai.settings).parent)
                        if value
                        else None
                    )
                    print(
                        role
                        + ": "
                        + (
                            str(path)
                            + (
                                " [arquivo encontrado]"
                                if path.is_file()
                                else " [arquivo ausente]"
                            )
                            if path
                            else "não configurado"
                        )
                    )
                return 0
            if len(values) != 2 or values[0] not in {"chat", "code", "agent", "engine"}:
                raise ValueError(
                    'Uso: jls ai gguf chat|code|agent "caminho/modelo.gguf" ou gguf engine "caminho/llama-server.exe"'
                )
            role, filename = values
            path = resolve_file(filename, Path.cwd()).resolve()
            if not path.is_file():
                raise ValueError("O arquivo selecionado não existe.")
            if role != "engine":
                with path.open("rb") as file:
                    valid = path.suffix.lower() == ".gguf" and file.read(4) == b"GGUF"
                if not valid:
                    raise ValueError("Selecione um arquivo GGUF válido.")
            key = (
                "JLS_AI_LLAMA_SERVER"
                if role == "engine"
                else "JLS_AI_GGUF_" + role.upper() + "_MODEL"
            )
            update_env_file(ai.settings, {key: str(path)})
            print("Arquivo configurado para " + role + ": " + str(path))
        elif command == "status":
            print(json.dumps(ai.status(), ensure_ascii=False))
        elif command in {"config", "settings"}:
            if command == "settings":
                from .settings_tui import settings_main

                return settings_main()
            if values in (["reset"], ["restaurar"]):
                manage(ai, "config", values)
                return 0
            elif values:
                if values[0] in {
                    "colors",
                    "speed",
                    "cores",
                    "velocidade",
                    "estilo",
                    "default_role",
                    "default_language",
                    "code_block_lang",
                    "include_examples",
                    "include_warnings",
                    "explain_examples",
                    "fix_verification",
                    "diagnostics_verbose",
                    "copilot_enabled",
                    "copilot_debounce",
                    "copilot_max_chars",
                    "copilot_auto_apply",
                    "run_timeout",
                    "papel",
                    "idioma_codigo",
                    "linguagem_codigo",
                    "bloco_codigo",
                }:
                    manage(ai, "config", values)
                    return 0
                if len(values) != 2 or values[0] not in asdict(ai.preferences):
                    raise ValueError("Use config [opção valor | reset].")
                key, value = values
                old = getattr(ai.preferences, key)
                ai.config.update(
                    **{
                        key: (
                            json.loads(value)
                            if type(old) in {int, float, bool}
                            else value
                        )
                    }
                )
            from ..core.settings_schema import BY_KEY as _BY

            merged = dict(asdict(ai.config.load()))
            for key in _BY:
                merged[key] = ai.settings.get(key)
            print(json.dumps(merged, ensure_ascii=False, indent=2))
        elif command == "clear":
            session = values[0] if values else os.environ.get("JLS_AI_CONVERSATION_ID")
            if not session:
                raise ValueError("Use clear dentro da conversa ou informe o ID.")
            if confirm("Excluir esta conversa?"):
                ai.clear_session(session)
        elif command == "history":
            action = values[0] if values else "list"
            if action == "list":
                print(
                    json.dumps(
                        ai.history.list(" ".join(values[1:])), ensure_ascii=False
                    )
                )
            elif action == "export" and len(values) == 2:
                print(json.dumps(ai.history.export(values[1]), ensure_ascii=False))
            elif action == "import" and len(values) == 2:
                p = Path(values[1])
                if p.stat().st_size > 512000:
                    raise ValueError("Importação excedeu 500 KiB.")
                print(
                    ai.history.import_document(
                        json.loads(p.read_text(encoding="utf-8"))
                    )
                )
            elif action == "rename" and len(values) >= 3:
                ai.history.rename(values[1], " ".join(values[2:]))
            else:
                raise ValueError(
                    "Uso: history [list | export ID | import arquivo | rename ID título]."
                )
        return 0
    except KeyboardInterrupt:
        print("Geração interrompida pelo usuário.", file=sys.stderr)
        return 130
    except (ValueError, OSError, RuntimeError) as error:
        print(str(error), file=sys.stderr)
        return 1
    finally:
        if ai:
            ai.close()
