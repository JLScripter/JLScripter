from __future__ import annotations

from typing import Any

from ..core.localization import Localizer
from ..core.response import AIResponse
from ..core.settings import SettingsManager
from .handlers import (
    CodeCommandHandler,
    CommandEnvironment,
    ConfigCommandHandler,
    FeatureCommandHandler,
    FileCommandHandler,
    HelpCommandHandler,
    InspectCommandHandler,
    KnowledgeCommandHandler,
    SessionCommandHandler,
    StatusCommandHandler,
)
from .models import CommandResult, ParsedCommand
from .registry import CommandRegistry


class CommandRouter:
    def __init__(
        self,
        registry: CommandRegistry,
        settings: SettingsManager,
        localizer: Localizer,
        knowledge: Any,
    ):
        self.registry = registry
        self.settings = settings
        self.localizer = localizer
        self.handlers = {
            "session": SessionCommandHandler(),
            "status": StatusCommandHandler(),
            "config": ConfigCommandHandler(),
            "feature": FeatureCommandHandler(),
            "help": HelpCommandHandler(),
            "code": CodeCommandHandler(knowledge),
            "file": FileCommandHandler(),
            "knowledge": KnowledgeCommandHandler(),
            "inspect": InspectCommandHandler(),
        }
        self.knowledge = knowledge

    def execute(self, command: ParsedCommand, memory: Any, language: str) -> AIResponse:
        definition = self.registry.resolve(command.name)
        env = CommandEnvironment(
            memory,
            self.settings,
            self.localizer,
            self.registry,
            self.knowledge,
            language,
        )
        if not definition:
            suggestions = self.registry.suggestions(command.name)
            text = env.t("commands.unknown", command=command.name)
            if suggestions:
                formatted = env.t("commands.or").join(
                    f"`{item}`" for item in suggestions
                )
                text += "\n" + env.t("commands.suggestion", suggestions=formatted)
            result = CommandResult(
                "CMD_UNKNOWN", text, False, data={"suggestions": suggestions}
            )
        else:
            try:
                result = self.handlers[definition.handler].execute(
                    definition, command, env
                )
            except (OSError, ValueError, UnicodeError) as error:
                result = CommandResult(definition.id, str(error), False)
        sections = result.sections or [{"kind": "paragraph", "text": result.text}]
        return AIResponse(
            text=result.text,
            intent="command",
            topic=None,
            confidence=1.0,
            confidence_level="alta",
            sections=sections,
            response_kind="command",
            command_id=result.command_id,
            command_success=result.success,
            language=language,
            response_plan="PLAN_COMMAND",
            self_check={"passed": True, "checks": ["command_bypassed_conversation"]},
        )
