"""Planos explícitos para atos de conversa."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Optional


@dataclass(frozen=True)
class ResponsePlan:
    id: str
    act: str
    include_code: bool = False
    include_example: bool = False
    repeat_previous: bool = False
    use_previous_topic: bool = False


class ResponsePlanner:
    PLANS = {
        "ACKNOWLEDGE": ResponsePlan("PLAN_ACK_SHORT", "ACKNOWLEDGE"),
        "AGREE": ResponsePlan("PLAN_AGREE_SHORT", "AGREE"),
        "CONFIRM": ResponsePlan("PLAN_CONFIRM_SHORT", "CONFIRM"),
        "DENY": ResponsePlan("PLAN_DENY_SHORT", "DENY"),
        "THANK": ResponsePlan("PLAN_THANK_SHORT", "THANK"),
        "STOP": ResponsePlan("PLAN_STOP", "STOP"),
        "REPEAT": ResponsePlan("PLAN_REPEAT", "REPEAT", repeat_previous=True),
        "CONTINUE": ResponsePlan(
            "PLAN_CONTINUE", "CONTINUE", include_example=True, use_previous_topic=True
        ),
        "CLARIFY": ResponsePlan(
            "PLAN_CLARIFY", "CLARIFY", include_example=True, use_previous_topic=True
        ),
        "CORRECT": ResponsePlan("PLAN_CORRECT", "CORRECT"),
        "DISAGREE": ResponsePlan("PLAN_DISAGREE", "DISAGREE"),
        "GREETING": ResponsePlan("PLAN_GREETING", "GREETING"),
        "GOODBYE": ResponsePlan("PLAN_GOODBYE", "GOODBYE"),
    }

    def for_act(self, act: Optional[str]) -> Optional[ResponsePlan]:
        return self.PLANS.get(act or "")
