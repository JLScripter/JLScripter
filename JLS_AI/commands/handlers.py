from __future__ import annotations

import json
import os
import shutil
import subprocess
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from ..agent.fixer import Fixer
from ..agent.workspace import AuthorizedWorkspace
from ..core.context import ShortMemory
from ..core.localization import Localizer
from ..core.settings import SettingsManager
from ..core.permissions import PermissionManager
from ..language.analyzer import JLSAnalyzer
from ..language.formatter import JLSFormatter
from .models import CommandDefinition, CommandResult, ParsedCommand
from .registry import CommandRegistry


@dataclass
class CommandEnvironment:
    memory: ShortMemory
    settings: SettingsManager
    localizer: Localizer
    registry: CommandRegistry
    knowledge: Any
    language: str

    def t(self, translation_key: str, **values: Any) -> str:
        return self.localizer.text(translation_key, self.language, **values)


class SessionCommandHandler:
    def execute(
        self,
        definition: CommandDefinition,
        command: ParsedCommand,
        env: CommandEnvironment,
    ) -> CommandResult:
        if definition.id in {"CMD_CLEAR", "CMD_RESET"}:
            env.memory.clear_conversation()
            key = (
                "commands.cleared" if definition.id == "CMD_CLEAR" else "commands.reset"
            )
            return CommandResult(definition.id, env.t(key))
        if definition.id == "CMD_CANCEL":
            pending = env.memory.context.acao_pendente
            env.memory.context.acao_pendente = None
            env.memory.context.entrada_esperada = None
            env.memory.context.tarefa_atual = None
            env.memory.context.estado_tarefa = "IDLE"
            return CommandResult(
                definition.id,
                env.t(
                    "commands.cancelled" if pending else "commands.nothing_to_cancel"
                ),
            )
        if definition.id == "CMD_HISTORY":
            if not env.memory.turns:
                return CommandResult(
                    definition.id,
                    (
                        "Histórico vazio."
                        if env.language == "pt-BR"
                        else "History is empty."
                    ),
                )
            lines = [
                f"{index}. {turn.user}"
                for index, turn in enumerate(env.memory.turns, 1)
            ]
            return CommandResult(definition.id, "\n".join(lines))
        context = env.memory.context
        data = {
            "topic": context.ultimo_assunto,
            "subtopic": context.subtopico_atual,
            "task": context.estado_tarefa,
            "pending_action": context.acao_pendente,
            "file": context.arquivo,
            "entities": context.entidades,
            "context_stack": context.pilha_contexto,
        }
        return CommandResult(
            definition.id, json.dumps(data, ensure_ascii=False, indent=2), data=data
        )


class StatusCommandHandler:
    def execute(
        self,
        definition: CommandDefinition,
        command: ParsedCommand,
        env: CommandEnvironment,
    ) -> CommandResult:
        s = env.settings
        state = lambda enabled: env.t(
            "commands.states.on" if enabled else "commands.states.off"
        )
        profile = env.t(f"commands.profiles.{s.profile}")
        language = env.t(f"commands.languages.{s.language}")
        context = env.memory.context
        lines = [
            env.t("status.title"),
            "",
            f"{env.t('status.profile')}: {profile}",
            f"{env.t('status.language')}: {language}",
            f"{env.t('status.mode')}: {context.estado_tarefa}",
            f"{env.t('status.file')}: {context.arquivo or '-'}",
            "",
            env.t("status.diagnostics"),
            f"  JLScript: {state(s.feature('native_diagnostics'))}",
            f"  JLS AI: {state(s.feature('ai_diagnostics'))}",
            "",
            env.t("status.assistance"),
            f"  {env.t('status.agent')}: {state(s.feature('agent_enabled'))}",
            f"  {env.t('status.suggestions')}: {state(s.feature('suggestions'))}",
            f"  {env.t('status.auto_explain')}: {state(s.feature('auto_explain'))}",
            f"  {env.t('status.auto_fix')}: {state(s.feature('auto_fix'))}",
            "",
            env.t("status.observation"),
            f"  {env.t('status.watcher')}: {state(s.feature('watch'))}",
            f"  {env.t('status.terminal')}: {state(s.feature('watch_terminal'))}",
            f"  {env.t('status.code')}: {state(s.feature('watch_code'))}",
            f"  {env.t('status.errors')}: {state(s.feature('watch_errors'))}",
            f"  {env.t('status.notifications')}: {state(s.feature('notifications'))}",
            "",
            env.t("status.interface"),
            f"  {env.t('status.typing')}: {state(s.feature('typing_effect'))}",
            f"  {env.t('status.spinner')}: {state(s.feature('spinner'))}",
            f"  {env.t('status.colors')}: {state(s.feature('colors'))}",
            f"  {env.t('status.emoji')}: {state(s.feature('emoji'))}",
            "",
            f"{env.t('status.internal_debug')}: {state(s.feature('debug'))}",
        ]
        lines.append(
            "\nObservação nativa: não implementada; nenhum watcher em execução."
            if env.language == "pt-BR"
            else "\nNative observation: not implemented; no watcher is running."
        )
        return CommandResult(definition.id, "\n".join(lines))


class ConfigCommandHandler:
    def execute(
        self,
        definition: CommandDefinition,
        command: ParsedCommand,
        env: CommandEnvironment,
    ) -> CommandResult:
        s = env.settings
        if definition.id == "CMD_PROFILE":
            if not command.args:
                return CommandResult(
                    definition.id, env.t(f"commands.profiles.{s.profile}")
                )
            value = s.set_profile(command.args[0])
            return CommandResult(
                definition.id,
                (
                    env.t("commands.saved", key="profile", value=value)
                    if value
                    else env.t("commands.invalid_profile")
                ),
                bool(value),
            )
        if definition.id == "CMD_LANGUAGE":
            if not command.args:
                return CommandResult(definition.id, s.language)
            value = s.set_language(command.args[0])
            return CommandResult(
                definition.id,
                (
                    env.t("commands.saved", key="language", value=value)
                    if value
                    else env.t("commands.invalid_language")
                ),
                bool(value),
            )
        if definition.id == "CMD_DIAGNOSTICS":
            if not command.args:
                return CommandResult(definition.id, s.diagnostics)
            value = s.set_diagnostics(command.args[0])
            return CommandResult(
                definition.id,
                (
                    env.t("commands.saved", key="diagnostics", value=value)
                    if value
                    else env.t("commands.invalid_diagnostics")
                ),
                bool(value),
            )
        if len(command.args) >= 2:
            key, value = command.args[0].casefold(), command.args[1]
            if s.set_feature(key, value):
                return CommandResult(
                    definition.id,
                    env.t(
                        "commands.saved", key=key, value="1" if s.feature(key) else "0"
                    ),
                )
            return CommandResult(definition.id, env.t("commands.invalid_bool"), False)
        features = {item.key: s.feature(item.key) for item in s.registry.all()}
        return CommandResult(
            definition.id,
            json.dumps(
                {
                    "profile": s.profile,
                    "language": s.language,
                    "diagnostics": s.diagnostics,
                    "features": features,
                },
                ensure_ascii=False,
                indent=2,
            ),
        )


class FeatureCommandHandler:
    SUBFEATURES = {
        "CMD_WATCH": {
            "code": "watch_code",
            "terminal": "watch_terminal",
            "errors": "watch_errors",
            "erros": "watch_errors",
            "tests": "watch_tests",
            "testes": "watch_tests",
            "files": "watch_files",
            "arquivos": "watch_files",
        },
        "CMD_NOTIFY": {"errors": "notify_errors", "erros": "notify_errors"},
    }

    def execute(
        self,
        definition: CommandDefinition,
        command: ParsedCommand,
        env: CommandEnvironment,
    ) -> CommandResult:
        key = definition.feature or ""
        args = list(command.args)
        subfeatures = self.SUBFEATURES.get(definition.id, {})
        if len(args) >= 2 and args[0].casefold() in subfeatures:
            key = subfeatures[args.pop(0).casefold()]
        if not args:
            return CommandResult(
                definition.id, f"{key} = {1 if env.settings.feature(key) else 0}"
            )
        if not env.settings.set_feature(key, args[0]):
            return CommandResult(definition.id, env.t("commands.invalid_bool"), False)
        return CommandResult(
            definition.id,
            env.t(
                "commands.saved",
                key=key,
                value="1" if env.settings.feature(key) else "0",
            ),
        )


class HelpCommandHandler:
    def execute(
        self,
        definition: CommandDefinition,
        command: ParsedCommand,
        env: CommandEnvironment,
    ) -> CommandResult:
        items = list(env.registry.for_profile(env.settings.profile))
        lines = [
            "JLS AI Commands" if env.language == "en-US" else "Comandos da JLS AI",
            "",
        ]
        category = None
        for item in items:
            if item.category != category:
                category = item.category
                lines.extend([env.t(f"commands.categories.{category}"), ""])
            lines.append(f"  {' / '.join(item.names)}")
            description = env.t(item.description_key)
            if description == item.description_key:
                description = item.usage
            lines.append(f"    {description}")
            if description != item.usage:
                lines.append(f"    {env.t('commands.usage')}: {item.usage}")
        return CommandResult(
            definition.id,
            "\n".join(lines).rstrip(),
            data={"commands": [item.id for item in items]},
        )


class CodeCommandHandler:
    def __init__(self, knowledge: Any):
        self.analyzer = JLSAnalyzer()
        self.formatter = JLSFormatter()
        self.fixer = Fixer(knowledge.documents["errors.json"])

    def execute(
        self,
        definition: CommandDefinition,
        command: ParsedCommand,
        env: CommandEnvironment,
    ) -> CommandResult:
        context = env.memory.context
        if definition.id == "CMD_RUN" and command.args:
            PermissionManager(env.settings).require("read_file")
            workspace = AuthorizedWorkspace(env.settings.workspace_root)
            path = workspace.resolve_jls(command.args[0])
            if path.suffix.casefold() != ".jls" or not path.is_file():
                return CommandResult(
                    definition.id, env.t("commands.missing_file"), False
                )
            context.arquivo = str(path)
            context.conteudo = workspace.read(path)
            context.codigo_atual = context.conteudo
        code = context.codigo_atual or context.conteudo or ""
        if definition.id == "CMD_CODE":
            return self._code_result(definition.id, code, env)
        if definition.id in {"CMD_RUN", "CMD_TEST"}:
            return self._run(definition.id, context.arquivo, command, env)
        if not code:
            return CommandResult(definition.id, env.t("commands.missing_code"), False)
        if definition.id == "CMD_FORMAT":
            formatted = self.formatter.format(code)
            return CommandResult(
                definition.id,
                formatted,
                sections=[{"kind": "code", "text": formatted, "language": "jls"}],
            )
        if definition.id == "CMD_FIX":
            fixed = self.fixer.propose(code, context.erro_atual)
            if not fixed or not fixed.corrected_code:
                text = (
                    "Nenhuma correção determinística segura foi encontrada."
                    if env.language == "pt-BR"
                    else "No safe deterministic fix was found."
                )
                return CommandResult(definition.id, text, False)
            return CommandResult(
                definition.id,
                fixed.corrected_code,
                sections=[
                    {"kind": "code", "text": fixed.corrected_code, "language": "jls"}
                ],
            )
        if definition.id == "CMD_LINT":
            result = self.analyzer.analyze_code(code)
            text = (
                "\n".join(result.diagnostics)
                if result.diagnostics
                else (
                    "Nenhum problema estrutural leve encontrado."
                    if env.language == "pt-BR"
                    else "No lightweight structural issue was found."
                )
            )
            return CommandResult(
                definition.id,
                text,
                data={"source": result.source, "diagnostics": result.diagnostics},
            )
        result = self.analyzer.analyze_code(code)
        parts = []
        if result.symbols.variables:
            parts.append("Variables: " + ", ".join(result.symbols.variables))
        if result.symbols.functions:
            parts.append("Functions: " + ", ".join(result.symbols.functions))
        if result.symbols.imports:
            parts.append("Imports: " + ", ".join(result.symbols.imports))
        text = "\n".join(parts) or (
            "Código JLScript reconhecido."
            if env.language == "pt-BR"
            else "JLScript code recognized."
        )
        return CommandResult(definition.id, text, data={"has_code": result.has_code})

    @staticmethod
    def _code_result(
        command_id: str, code: str, env: CommandEnvironment
    ) -> CommandResult:
        if not code:
            return CommandResult(command_id, env.t("commands.missing_code"), False)
        return CommandResult(
            command_id,
            code,
            sections=[{"kind": "code", "text": code, "language": "jls"}],
        )

    @staticmethod
    def _run(
        command_id: str,
        filename: str | None,
        command: ParsedCommand,
        env: CommandEnvironment,
    ) -> CommandResult:
        PermissionManager(env.settings).require("execute")
        configured = os.environ.get("JLS_EXECUTABLE")
        executable = (
            configured
            if configured and Path(configured).is_file()
            else shutil.which("jls")
        )
        if command_id == "CMD_TEST":
            if not executable:
                return CommandResult(
                    command_id,
                    (
                        "jls não encontrado."
                        if env.language == "pt-BR"
                        else "jls was not found."
                    ),
                    False,
                )
            cwd = str(env.settings.workspace_root)
            process = subprocess.run(
                [executable, "--no-color", "test"],
                cwd=cwd,
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=30,
                check=False,
            )
        else:
            if not filename:
                return CommandResult(command_id, env.t("commands.missing_file"), False)
            PermissionManager(env.settings).require("read_file")
            path = AuthorizedWorkspace(env.settings.workspace_root).resolve_jls(
                filename
            )
            if not executable or not path.is_file():
                return CommandResult(command_id, env.t("commands.missing_file"), False)
            args = [executable, "--no-color", "run", str(path)]
            if command.flags.get("debug"):
                args.insert(2, "--debug")
            process = subprocess.run(
                args,
                cwd=str(path.parent),
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=30,
                check=False,
            )
        output = (process.stdout + process.stderr).strip()
        return CommandResult(
            command_id,
            output,
            process.returncode == 0,
            data={"exit_code": process.returncode},
        )


class FileCommandHandler:
    def execute(
        self,
        definition: CommandDefinition,
        command: ParsedCommand,
        env: CommandEnvironment,
    ) -> CommandResult:
        context = env.memory.context
        if definition.id == "CMD_FILE":
            return CommandResult(
                definition.id,
                context.arquivo or env.t("commands.missing_file"),
                bool(context.arquivo),
            )
        PermissionManager(env.settings).require("read_file")
        workspace = AuthorizedWorkspace(env.settings.workspace_root)
        base = env.settings.workspace_root
        if definition.id == "CMD_FILES":
            files = []
            for item in base.glob("*.jls"):
                try:
                    files.append(str(workspace.resolve_jls(item)))
                except PermissionError:
                    continue
            files.sort()
            return CommandResult(
                definition.id,
                "\n".join(files) if files else env.t("commands.missing_file"),
            )
        if definition.id == "CMD_OPEN":
            if not command.args:
                return CommandResult(
                    definition.id, env.t("commands.missing_file"), False
                )
            path = workspace.resolve_jls(command.args[0])
            if path.suffix.casefold() != ".jls" or not path.is_file():
                return CommandResult(
                    definition.id, env.t("commands.missing_file"), False
                )
            context.arquivo = str(path)
            context.conteudo = workspace.read(path)
            context.codigo_atual = context.conteudo
            return CommandResult(definition.id, str(path))
        if not context.arquivo or not Path(context.arquivo).is_file():
            return CommandResult(definition.id, env.t("commands.missing_file"), False)
        context.conteudo = workspace.read(context.arquivo)
        context.codigo_atual = context.conteudo
        return CommandResult(
            definition.id,
            "Arquivo recarregado." if env.language == "pt-BR" else "File reloaded.",
        )


class KnowledgeCommandHandler:
    def execute(
        self,
        definition: CommandDefinition,
        command: ParsedCommand,
        env: CommandEnvironment,
    ) -> CommandResult:
        topic = (
            command.args[0].casefold()
            if command.args
            else env.memory.context.ultimo_assunto
        )
        entry = env.knowledge.topic(topic)
        if not entry:
            return CommandResult(
                definition.id,
                (
                    "Informe um assunto conhecido."
                    if env.language == "pt-BR"
                    else "Provide a known topic."
                ),
                False,
            )
        if definition.id == "CMD_EXAMPLES":
            examples = entry.get("examples", [])
            text = (
                "\n\n".join(examples)
                if examples
                else (
                    "Nenhum exemplo catalogado."
                    if env.language == "pt-BR"
                    else "No example is catalogued."
                )
            )
            return CommandResult(
                definition.id,
                text,
                sections=[
                    {"kind": "code", "text": value, "language": "jls"}
                    for value in examples
                ],
            )
        return CommandResult(
            definition.id,
            entry["description"],
            data={"sources": entry.get("sources", [])},
        )


class InspectCommandHandler:
    def execute(
        self,
        definition: CommandDefinition,
        command: ParsedCommand,
        env: CommandEnvironment,
    ) -> CommandResult:
        if definition.id == "CMD_MEMORY":
            data = env.memory.to_dict()
        elif definition.id == "CMD_RULES":
            data = {
                "count": len(env.knowledge.rules),
                "ids": [item["id"] for item in env.knowledge.rules],
            }
        elif definition.id == "CMD_TOKENS":
            tokens = env.knowledge.semantic_tokens["tokens"]
            data = {"count": len(tokens), "ids": [item["id"] for item in tokens]}
        else:
            data = {"events": env.memory.context.eventos}
        return CommandResult(
            definition.id, json.dumps(data, ensure_ascii=False, indent=2), data=data
        )
