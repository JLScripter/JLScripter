from __future__ import annotations

import difflib
import json
from pathlib import Path
from typing import Iterable, Optional

from ..core.features import PROFILE_ORDER
from .models import CommandDefinition


class CommandRegistry:
    def __init__(self, path: Path | None = None):
        source = path or Path(__file__).resolve().parents[1] / "data" / "commands.json"
        document = json.loads(source.read_text(encoding="utf-8"))
        self.definitions = [CommandDefinition(**item) for item in document["commands"]]
        self.by_name = {
            name.casefold(): definition
            for definition in self.definitions
            for name in definition.names
        }

    def resolve(self, name: str) -> Optional[CommandDefinition]:
        return self.by_name.get(name.casefold())

    def suggestions(self, name: str, limit: int = 2) -> list[str]:
        matches = difflib.get_close_matches(
            name.casefold(), list(self.by_name), n=1, cutoff=0.55
        )
        if not matches:
            return []
        return self.by_name[matches[0]].names[:limit]

    def for_profile(self, profile: str) -> Iterable[CommandDefinition]:
        level = PROFILE_ORDER.get(profile, PROFILE_ORDER["assisted"])
        return [
            item
            for item in self.definitions
            if level >= PROFILE_ORDER.get(item.minimum_profile, 0)
        ]

    def names_for_profile(self, profile: str) -> list[str]:
        return [
            name
            for definition in self.for_profile(profile)
            for name in definition.names
        ]
