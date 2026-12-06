"""Optional model providers. Importing this package never contacts a service."""

from .http_chat import HTTPChatProvider
from .types import Generation, ProviderError, StreamEvent

__all__ = ["HTTPChatProvider", "Generation", "ProviderError", "StreamEvent"]
