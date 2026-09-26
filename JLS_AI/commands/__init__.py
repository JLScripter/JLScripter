"""Sistema oficial de comandos da JLS AI."""

from .parser import CommandDetector, CommandParser
from .registry import CommandRegistry
from .router import CommandRouter

__all__ = ["CommandDetector", "CommandParser", "CommandRegistry", "CommandRouter"]
