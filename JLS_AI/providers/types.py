"""Provider contract shared by terminal and Studio; model output is data only."""

from dataclasses import dataclass, field
from threading import Event
from typing import Iterator, Protocol


class ProviderError(RuntimeError):
    def __init__(self, message: str, code: str = "provider_error"):
        super().__init__(message)
        self.code = code


@dataclass(frozen=True)
class Generation:
    model: str
    messages: list[dict[str, str]]
    temperature: float = 0.5
    max_tokens: int = 2048
    timeout: float = 120
    retries: int = 1
    reasoning: str | None = None


@dataclass(frozen=True)
class StreamEvent:
    type: str
    content: str = ""
    stats: dict = field(default_factory=dict)

    def to_dict(self) -> dict:
        if self.type == "metadata":
            return {"type": "metadata", "metadata": self.stats}
        return {
            "type": self.type,
            **({"content": self.content} if self.content else {}),
            **({"stats": self.stats} if self.type == "done" else {}),
        }


class ChatProvider(Protocol):
    def stream(self, request: Generation, cancel: Event) -> Iterator[StreamEvent]: ...
    def models(self, timeout: float = 15) -> list[str]: ...
