from __future__ import annotations

import shlex
from typing import Optional

from .models import ParsedCommand


class CommandDetector:
    def is_command(self, message: str) -> bool:
        stripped = message.strip()
        return bool(stripped.startswith(".") and "\n" not in stripped and not stripped.startswith("```"))


class CommandParser:
    def parse(self, message: str) -> Optional[ParsedCommand]:
        if not CommandDetector().is_command(message):
            return None
        try:
            parts = shlex.split(message.strip(), posix=True)
        except ValueError:
            parts = message.strip().split()
        if not parts:
            return None
        args: list[str] = []
        flags: dict[str, object] = {}
        index = 1
        while index < len(parts):
            item = parts[index]
            if item.startswith("--"):
                key_value = item[2:].split("=", 1)
                flags[key_value[0]] = key_value[1] if len(key_value) == 2 else True
            else:
                args.append(item)
            index += 1
        return ParsedCommand(message, parts[0].casefold(), args, flags)
