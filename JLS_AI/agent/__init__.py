"""Modo agente read-only para arquivos .jls explicitamente autorizados."""

from .agent import JLSAgent
from .fixer import FixResult, Fixer

__all__ = ["FixResult", "Fixer", "JLSAgent"]
