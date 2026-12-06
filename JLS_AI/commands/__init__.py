"""Built-in AI command registry.

Each entry exposes a name, aliases, description, and a Python callable that
returns an AIResponse. Commands are evaluated against the user's message
without involving the language model. This is shared by the terminal, the
VS Code bridge and the Studio so the same ``/foo`` works everywhere.
"""
from __future__ import annotations

import json
import os
import shlex
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Callable, Iterable

from ..core.response import AIResponse

Handler = Callable[["CommandContext", list[str]], AIResponse]

@dataclass(frozen = True)
class CommandSpec:
                name: str
                aliases: tuple[str, ...] = ()
                description_pt: str = ""
                description_en: str = ""
                group: str = "misc"
                args: tuple[str, ...] = ()
                handler_name: str = ""
                requires_session: bool = True

                def describe(self, language: str) -> str:
                                description = self.description_en if language == "en-US" else self.description_pt
                                parts = ["/" + self.name]
                                if self.args:
                                                parts.append(" ".join("<" + arg + ">" for arg in self.args))
                                if self.aliases:
                                                parts.append("(alias: " + ", ".join("/" + a for a in self.aliases) + ")")
                                text = " ".join(parts) + " - " + description
                                return text

@dataclass
class CommandContext:
                ai: Any
                session: str = "cli"
                language: str = "pt-BR"
                working_directory: Path = field(default_factory = Path.cwd)

                def status(self) -> dict:
                                return self.ai.status()

                def clear(self) -> None:
                                self.ai.clear_session(self.session)

COMMANDS: list[CommandSpec] = []

def register(spec: CommandSpec) -> CommandSpec:
                COMMANDS.append(spec)
                return spec

def _language_label(value: str) -> str:
                return{"auto": "automático", "pt-BR": "português", "en-US": "inglês"}.get(value, value)

def cmd_help(ctx: CommandContext, args: list[str]) -> AIResponse:
                lines = ["Comandos disponíveis:"]
                for spec in COMMANDS:
                                lines.append("  " + spec.describe(ctx.language))
                return AIResponse("\n".join(lines), "", "", command_id = "HELP")

def cmd_status(ctx: CommandContext, args: list[str]) -> AIResponse:
                snapshot = ctx.status()
                return AIResponse(
                                json.dumps(snapshot, ensure_ascii = False, indent = 2),
                                "",
                                "",
                                command_id = "STATUS",
                )

def cmd_models(ctx: CommandContext, args: list[str]) -> AIResponse:
                try:
                                names = ctx.ai.models()
                except (ValueError, OSError, RuntimeError) as error:
                                raise ValueError(str(error)) from error
                if not names:
                                return AIResponse("Catálogo vazio.", "", "", command_id = "MODELS")
                return AIResponse("\n".join(names), "", "", command_id = "MODELS")

def cmd_model(ctx: CommandContext, args: list[str]) -> AIResponse:
                if not args:
                                status = ctx.status()
                                return AIResponse(
                                                "Modelo atual: " + str(status.get("model") or "(nenhum)"),
                                                "",
                                                "",
                                                command_id = "MODEL",
                                )
                name = " ".join(args)
                ctx.ai.config.update(model = name)
                from ..core.provider_environment import update_env_file

                update_env_file(ctx.ai.settings, {"JLS_AI_PRIMARY_MODEL": name})
                return AIResponse("Modelo atualizado: " + name, "", "", command_id = "MODEL")

def cmd_config(ctx: CommandContext, args: list[str]) -> AIResponse:
                if not args:
                                preferences = ctx.ai.preferences
                                lines = [
                                                "Velocidade: " + preferences.speed,
                                                "Estilo: " + preferences.response_style,
                                                "Modelo: " + preferences.model,
                                                "Max tokens: " + str(preferences.max_tokens),
                                                "Temperatura: " + str(preferences.temperature),
                                                "Timeout: " + str(preferences.timeout) + "s",
                                                "Idioma: " + _language_label(ctx.ai.settings.get("language")),
                                                "Cores: " +("on" if ctx.ai.settings.get("colors") else "off"),
                                ]
                                return AIResponse("\n".join(lines), "", "", command_id = "CONFIG")
                key, *rest = args
                if not rest:
                                raise ValueError("Uso: /config chave valor")
                raw = " ".join(rest)
                asdict = ctx.ai.preferences.__dict__
                if key in asdict:
                                old = asdict[key]
                                if isinstance(old, bool):
                                                value = raw.casefold() in{"1", "true", "on", "sim", "yes"}
                                elif isinstance(old, int):
                                                value = int(raw)
                                elif isinstance(old, float):
                                                value = float(raw)
                                else:
                                                value = raw
                                ctx.ai.config.update(**{key: value})
                                return AIResponse(f"Configuração salva: {key} = {value}", "", "", command_id = "CONFIG")
                # /config is routed here before the conversational command
                # handler. Keep PT/EN aliases aligned with the persisted
                # settings contract instead of rejecting colors in English.
                key = {"cores": "colors"}.get(key, key)
                from ..core.settings_schema import BY_KEY
                if key in BY_KEY:
                                ctx.ai.settings.set(key, raw)
                                value = ctx.ai.settings.get(key)
                                return AIResponse(
                                                f"Configuração salva: {key} = {value}",
                                                "",
                                                "",
                                                command_id = "CONFIG",
                                )
                raise ValueError("Opção desconhecida: " + key)

def cmd_history(ctx: CommandContext, args: list[str]) -> AIResponse:
                rows = ctx.ai.history.list(" ".join(args))
                return AIResponse(
                                json.dumps(rows, ensure_ascii = False, indent = 2),
                                "",
                                "",
                                command_id = "HISTORY",
                )

def cmd_clear(ctx: CommandContext, args: list[str]) -> AIResponse:
                ctx.ai.clear_session(ctx.session)
                return AIResponse("Conversa atual limpa.", "", "", command_id = "CLEAR")

def cmd_memory(ctx: CommandContext, args: list[str]) -> AIResponse:
                from ..core.maintenance import Maintenance

                maintenance = Maintenance(ctx.ai)
                if args == ["clear"]:
                                if ctx.session:
                                                maintenance.clear_current(ctx.session)
                                else:
                                                maintenance.clear_history()
                                return AIResponse("Memória limpa.", "", "", command_id = "MEMORY")
                info = maintenance.info()
                return AIResponse(
                                f"Conversas: {info['conversations']}\nMensagens: {info['messages']}",
                                "",
                                "",
                                command_id = "MEMORY",
                )

def cmd_cache(ctx: CommandContext, args: list[str]) -> AIResponse:
                from ..core.maintenance import Maintenance

                maintenance = Maintenance(ctx.ai)
                if args == ["clear"]:
                                return AIResponse(maintenance.clear_cache(), "", "", command_id = "CACHE")
                info = maintenance.info()
                return AIResponse(
                                "Modelo local: "
                                +("sim" if info["local_model_loaded"] else "não")
                                + "\nProvedores ativos: "
                                + str(info["provider_sessions"]),
                                "",
                                "",
                                command_id = "CACHE",
                )

def cmd_lang(ctx: CommandContext, args: list[str]) -> AIResponse:
                if not args:
                                current = ctx.ai.settings.get("language")
                                return AIResponse(
                                                "Idioma atual: " + _language_label(current), "", "", command_id = "LANG"
                                )
                value = args[0]
                if value not in{"auto", "pt-BR", "en-US"}:
                                raise ValueError("Use auto, pt-BR ou en-US.")
                ctx.ai.settings.set("language", value)
                return AIResponse("Idioma atualizado.", "", "", command_id = "LANG")

def cmd_role(ctx: CommandContext, args: list[str]) -> AIResponse:
                """Change the default role used by the next conversation messages."""
                if not args:
                                status = ctx.status()
                                return AIResponse(
                                                "Papel padrão: " + str(status.get("default_role", "chat")),
                                                "",
                                                "",
                                                command_id = "ROLE",
                                )
                name = args[0]
                if name not in{"chat", "code", "agent"}:
                                raise ValueError("Use chat, code ou agent.")
                ctx.ai.settings.session_overrides["default_role"] = name
                return AIResponse("Papel padrão atualizado para " + name, "", "", command_id = "ROLE")

def cmd_exit(ctx: CommandContext, args: list[str]) -> AIResponse:
                raise SystemExit(0)

register(CommandSpec("help", aliases = ("ajuda",), description_pt = "Mostra esta ajuda.",
                                                                                    description_en = "Show this help.", handler_name = "cmd_help"))
register(CommandSpec("status", aliases = ("estado",), description_pt = "Resumo da sessão.",
                                                                                    description_en = "Session summary.", handler_name = "cmd_status"))
register(CommandSpec("models", aliases = ("modelos",), description_pt = "Lista modelos disponíveis.",
                                                                                    description_en = "List available models.", handler_name = "cmd_models"))
register(CommandSpec("model", args = ("nome",), description_pt = "Seleciona o modelo padrão.",
                                                                                    description_en = "Select default model.", handler_name = "cmd_model"))
register(CommandSpec("config", args = ("chave", "valor"), description_pt = "Ajusta preferências.",
                                                                                    description_en = "Adjust preferences.", handler_name = "cmd_config"))
register(CommandSpec("history", args = ("filtro",), description_pt = "Lista conversas salvas.",
                                                                                    description_en = "List saved conversations.", handler_name = "cmd_history"))
register(CommandSpec("clear", aliases = ("limpar",), description_pt = "Limpa a conversa atual.",
                                                                                    description_en = "Clear the current conversation.", handler_name = "cmd_clear"))
register(CommandSpec("memory", args = ("acao",), description_pt = "Memória de conversas.",
                                                                                    description_en = "Conversation memory.", handler_name = "cmd_memory"))
register(CommandSpec("cache", args = ("acao",), description_pt = "Cache do modelo local.",
                                                                                    description_en = "Local model cache.", handler_name = "cmd_cache"))
register(CommandSpec("lang", args = ("idioma",), description_pt = "Define o idioma das respostas.",
                                                                                    description_en = "Set the response language.", handler_name = "cmd_lang"))
register(CommandSpec("role", args = ("papel",), description_pt = "Define o papel padrão do modelo.",
                                                                                    description_en = "Set default model role.", handler_name = "cmd_role"))
register(CommandSpec("exit", aliases = ("sair", "quit"), description_pt = "Encerra a conversa.",
                                                                                    description_en = "End the conversation.", handler_name = "cmd_exit"))

def lookup(name: str) -> CommandSpec | None:
                key = name.casefold().lstrip("/")
                for spec in COMMANDS:
                                if spec.name.casefold() == key:
                                                return spec
                                for alias in spec.aliases:
                                                if alias.casefold() == key:
                                                                return spec
                return None

def invoke(ctx: CommandContext, name: str, rest: list[str]) -> AIResponse:
                spec = lookup(name)
                if spec is None:
                                raise ValueError("Comando desconhecido: " + name + ". Use /help.")
                handler = globals().get(spec.handler_name)
                if handler is None:
                                raise ValueError("Comando não implementado: " + name)
                return handler(ctx, rest)

def parse_message(message: str) -> tuple[str, list[str]] | None:
                stripped = message.strip()
                if not stripped.startswith("/"):
                                return None
                parts = shlex.split(stripped, posix = False)
                return parts[0].lstrip("/"), [p.strip("\"'") for p in parts[1:]]

def known_names() -> Iterable[str]:
                seen: set[str] = set()
                for spec in COMMANDS:
                                for token in(spec.name, *spec.aliases):
                                                if token not in seen:
                                                                seen.add(token)
                                                                yield token
