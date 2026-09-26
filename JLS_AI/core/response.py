"""Contrato estruturado compartilhado por CLI, JLShell e VS Code."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any, Dict, List, Optional


@dataclass
class AIResponse:
    text: str
    intent: str
    topic: Optional[str]
    confidence: float
    confidence_level: str
    code_blocks: List[str] = field(default_factory=list)
    suggestions: List[str] = field(default_factory=list)
    sources: List[str] = field(default_factory=list)
    debug: Dict[str, Any] = field(default_factory=dict)
    sections: List[Dict[str, Any]] = field(default_factory=list)
    activity: Optional[str] = None
    rule_id: Optional[str] = None
    example_id: Optional[str] = None
    response_template_ids: List[str] = field(default_factory=list)
    debug_text: str = ""
    response_kind: str = "conversation"
    command_id: Optional[str] = None
    command_success: Optional[bool] = None
    conversation_act: Optional[str] = None
    language: str = "pt-BR"
    response_plan: Optional[str] = None
    self_check: Dict[str, Any] = field(default_factory=dict)
    domains: List[str] = field(default_factory=list)
    subtopic: Optional[str] = None

    def to_dict(self, compatibility: bool = False) -> Dict[str, Any]:
        payload: Dict[str, Any] = {
            "text": self.text,
            "intent": self.intent,
            "topic": self.topic,
            "confidence": self.confidence,
            "confidence_level": self.confidence_level,
            "code_blocks": self.code_blocks,
            "suggestions": self.suggestions,
            "sources": self.sources,
        }
        if self.debug:
            payload["debug"] = self.debug
        if self.sections:
            payload["sections"] = self.sections
        if self.activity:
            payload["activity"] = self.activity
        if self.rule_id:
            payload["rule_id"] = self.rule_id
        if self.example_id:
            payload["example_id"] = self.example_id
        if self.response_template_ids:
            payload["response_template_ids"] = self.response_template_ids
        if self.debug_text:
            payload["debug_text"] = self.debug_text
        payload["response_kind"] = self.response_kind
        payload["language"] = self.language
        if self.command_id:
            payload["command_id"] = self.command_id
        if self.command_success is not None:
            payload["command_success"] = self.command_success
        if self.conversation_act:
            payload["conversation_act"] = self.conversation_act
        if self.response_plan:
            payload["response_plan"] = self.response_plan
        if self.self_check:
            payload["self_check"] = self.self_check
        if self.domains:
            payload["domains"] = self.domains
        if self.subtopic:
            payload["subtopic"] = self.subtopic
        if compatibility:
            payload.update({"type": "response", "sucesso": True, "resposta": self.text})
        return payload
