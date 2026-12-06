"""Model response and backwards-compatible native JSON envelope."""

from dataclasses import dataclass, field


@dataclass
class AIResponse:
    text: str
    provider: str
    model: str
    sources: list[str] = field(default_factory=list)
    usage: dict = field(default_factory=dict)
    command_id: str = ""
    command_success: bool = True

    def to_dict(self, compatibility=False):
        value = {
            "text": self.text,
            "provider": self.provider,
            "model": self.model,
            "sources": self.sources,
            "usage": self.usage,
            "response_kind": "conversation",
        }
        if compatibility:
            value.update(type="response", sucesso=True, resposta=self.text)
        if self.command_id:
            value.update(
                response_kind="command",
                command_id=self.command_id,
                command_success=self.command_success,
            )
        return value
