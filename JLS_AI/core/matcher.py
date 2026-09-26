"""Operacoes de correspondencia sem substring acidental."""

from __future__ import annotations

import re
from functools import lru_cache
from typing import Iterable, Set


def tokens(text: str) -> Set[str]:
    return set(re.findall(r"[a-z_][a-z0-9_]*|jl\d{3}", text.casefold()))


def contains_phrase(text: str, phrase: str) -> bool:
    return _phrase_pattern(phrase.casefold()).search(text.casefold()) is not None


@lru_cache(maxsize=4096)
def _phrase_pattern(phrase: str) -> re.Pattern[str]:
    expression = r"(?<!\w)" + re.escape(phrase).replace(r"\ ", r"\s+") + r"(?!\w)"
    return re.compile(expression)


def overlap_ratio(left: Iterable[str], right: Iterable[str]) -> float:
    left_set, right_set = set(left), set(right)
    if not left_set or not right_set:
        return 0.0
    return len(left_set & right_set) / len(right_set)
