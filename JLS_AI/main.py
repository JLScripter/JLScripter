"""CLI, REPL e protocolo de integracao da JLS AI."""

from __future__ import annotations

import argparse
import base64
import binascii
import json
import os
import sys
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from JLS_AI import __version__
from JLS_AI.core.engine import JLSAIEngine
from JLS_AI.integration.jlshell import decode_request, encode_error, encode_response
from JLS_AI.integration.renderers import TerminalRenderer
from JLS_AI.tools.validate_data import validate_all


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="JLS AI - assistente deterministica especializada em JLScript"
    )
    parser.add_argument(
        "command", nargs="?", help="protocol, ask, update ou uma pergunta"
    )
    parser.add_argument("value", nargs="?", help="payload base64 ou texto")
    parser.add_argument("extra", nargs="*", help=argparse.SUPPRESS)
    parser.add_argument(
        "--debug",
        action="store_true",
        help="mostra a decisao de intent/topic/confianca",
    )
    parser.add_argument(
        "--validate", action="store_true", help="valida todos os JSON/JSONL"
    )
    parser.add_argument("--version", action="store_true", help="mostra a versao")
    return parser


def make_engine() -> JLSAIEngine:
    return JLSAIEngine(session_id=os.environ.get("JLS_AI_CONVERSATION_ID"))


def render_terminal(response: object, engine: JLSAIEngine) -> str:
    sections = getattr(response, "sections", [])
    if not sections:
        return str(getattr(response, "text", ""))
    return TerminalRenderer(
        ansi=sys.stdout.isatty() and engine.settings.feature("colors"),
        emoji=engine.settings.feature("emoji"),
    ).render(sections)


def protocol(encoded: str) -> int:
    try:
        payload = decode_request(encoded)
        if payload.get("type") not in (None, "ask"):
            print(encode_error("Tipo de protocolo nao suportado nesta versao."))
            return 1
        question = str(payload.get("pergunta", payload.get("message", "")))
        response = make_engine().process(
            question, payload.get("context"), bool(payload.get("debug"))
        )
        print(encode_response(response))
        return 0
    except Exception as error:
        print(encode_error(str(error)))
        return 1


def legacy_ask(encoded: str, debug: bool = False) -> int:
    """Atende o contrato historico ``ask-b64`` com uma pergunta UTF-8 crua."""
    try:
        question = base64.b64decode(encoded, validate=True).decode("utf-8")
    except (binascii.Error, UnicodeError, ValueError) as error:
        print(f"Erro: pergunta base64 invalida: {error}", file=sys.stderr)
        return 1
    if not question.strip():
        print("Erro: a pergunta decodificada esta vazia.", file=sys.stderr)
        return 1
    engine = make_engine()
    response = engine.process(question, debug=debug)
    print(
        json.dumps(response.to_dict(), ensure_ascii=False, indent=2)
        if debug
        else render_terminal(response, engine)
    )
    return 0


def interactive(debug: bool = False) -> int:
    engine = make_engine()
    print("JLS AI")
    print("Digite 'sair' para encerrar.\n")
    while True:
        try:
            message = input("> ").strip()
        except (EOFError, KeyboardInterrupt):
            print()
            return 0
        if message.casefold() in {"sair", "exit"}:
            return 0
        if not message:
            continue
        response = engine.process(message, debug=debug)
        print(render_terminal(response, engine))
        if debug:
            print("\n[debug]")
            print(f"intent      > {response.intent}")
            print(f"topic       > {response.topic or '-'}")
            print(
                f"confidence  > {response.confidence:.2f} ({response.confidence_level})"
            )
            print(
                f"source      > {', '.join(response.sources) if response.sources else '-'}"
            )
            print(f"decision    > {json.dumps(response.debug, ensure_ascii=False)}")
        print()


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    if args.version:
        print(f"JLS_AI {__version__}")
        return 0
    if args.command == "settings":
        from JLS_AI.integration.settings_tui import settings_main
        return settings_main()
    if args.command == "status":
        from JLS_AI.core.settings import SettingsManager
        from JLS_AI.core.permissions import PermissionManager
        settings = SettingsManager()
        engine = make_engine()
        print("JLS AI: motor determinístico local carregado; sem LLM/API/telemetria.")
        print("Catálogos carregados: " + str(len(engine.knowledge.documents)))
        print("Observação: desligada (watcher nativo ainda não implementado).")
        print("Permissões deste workspace: " + json.dumps(PermissionManager(settings).status(), ensure_ascii=False))
        print("Configuração: " + str(settings.path))
        for issue in settings.issues:
            print("Aviso: " + issue)
        return 0 if not settings.issues else 1
    if args.validate or args.command == "update":
        issues, summary = validate_all(Path(__file__).resolve().parent)
        print(json.dumps(summary, ensure_ascii=False, indent=2))
        if issues:
            for issue in issues:
                print(f"[erro] {issue}", file=sys.stderr)
            return 1
        print("Base JLS AI valida e sincronizada com as fontes verificadas.")
        return 0
    if args.command == "protocol":
        if not args.value:
            print(encode_error("Payload base64 ausente."))
            return 1
        return protocol(args.value)
    if args.command == "ask-b64":
        if not args.value:
            print("Erro: payload base64 ausente.", file=sys.stderr)
            return 1
        return legacy_ask(args.value, args.debug)
    if args.command == "ask":
        question = " ".join(part for part in [args.value, *args.extra] if part)
        engine = make_engine()
        response = engine.process(question, debug=args.debug)
        print(
            json.dumps(response.to_dict(), ensure_ascii=False, indent=2)
            if args.debug
            else render_terminal(response, engine)
        )
        return 0
    if args.command:
        question = " ".join(
            part for part in [args.command, args.value, *args.extra] if part
        )
        engine = make_engine()
        response = engine.process(question, debug=args.debug)
        print(
            json.dumps(response.to_dict(), ensure_ascii=False, indent=2)
            if args.debug
            else render_terminal(response, engine)
        )
        return 0
    return interactive(args.debug)


if __name__ == "__main__":
    raise SystemExit(main())
