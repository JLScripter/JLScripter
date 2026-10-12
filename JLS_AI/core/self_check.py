"""Validação determinística do plano antes de expor a resposta."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import List

from .response import AIResponse
from .response_planner import ResponsePlan


@dataclass
class SelfCheckResult:
    passed: bool
    checks: List[str] = field(default_factory=list)
    failures: List[str] = field(default_factory=list)


class SelfCheck:
    def validate(
        self,
        response: AIResponse,
        plan: ResponsePlan | None,
        expected_language: str | None = None,
        command_expected: bool = False,
    ) -> SelfCheckResult:
        checks = [
            "response_not_empty",
            "language_matches",
            "conversation_act_plan",
            "topic_consistency",
            "command_routing",
            "code_provenance",
            "feature_policy",
        ]
        failures: List[str] = []
        if not response.text.strip():
            failures.append("empty_response")
        if plan and plan.act == "ACKNOWLEDGE":
            checks.append("acknowledge_has_no_technical_content")
            if response.code_blocks or any(
                section.get("kind") in {"code", "heading", "tip"}
                for section in response.sections
            ):
                failures.append("acknowledge_contains_technical_section")
            if len(response.text) > 120:
                failures.append("acknowledge_too_long")
        if expected_language and response.language != expected_language:
            failures.append("language_mismatch")
        if command_expected and response.response_kind != "command":
            failures.append("command_entered_conversation_pipeline")
        if plan and plan.use_previous_topic and not response.topic:
            failures.append("context_topic_missing")
        if (
            response.code_blocks
            and response.response_kind != "command"
            and not response.example_id
            and not response.sources
        ):
            failures.append("code_without_provenance")
        return SelfCheckResult(not failures, checks, failures)
