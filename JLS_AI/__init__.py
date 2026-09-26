"""API publica da assistente deterministica especializada em JLScript."""

from .core.context import AIContext
from .core.engine import JLSAIEngine
from .core.response import AIResponse

__all__ = ["AIContext", "AIResponse", "JLSAIEngine"]
__version__ = "1.0.0"
