from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any, Dict, List, Optional


@dataclass(frozen=True)
class CommandDefinition:
    id: str
    names: List[str]
    category: str
    description_key: str
    usage: str
    handler: str
    minimum_profile: str = "basic"
    feature: Optional[str] = None


@dataclass(frozen=True)
class ParsedCommand:
    raw: str
    name: str
    args: List[str] = field(default_factory=list)
    flags: Dict[str, Any] = field(default_factory=dict)


@dataclass
class CommandResult:
    command_id: str
    text: str
    success: bool = True
    sections: List[Dict[str, Any]] = field(default_factory=list)
    data: Dict[str, Any] = field(default_factory=dict)
