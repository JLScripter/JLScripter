"""Catálogo declarativo das capacidades configuráveis da JLS AI."""

from __future__ import annotations

import json
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, Iterable


PROFILE_ORDER = {"basic": 0, "assisted": 1, "advanced": 2, "developer": 3, "custom": 4}


@dataclass(frozen=True)
class FeatureDefinition:
    id: str
    key: str
    category: str
    default_enabled: bool
    minimum_profile: str
    experimental: bool
    description_key: str


class FeatureRegistry:
    def __init__(self, path: Path | None = None):
        source = path or Path(__file__).resolve().parents[1] / "data" / "features.json"
        document = json.loads(source.read_text(encoding="utf-8"))
        self._items = {
            item["key"]: FeatureDefinition(**item) for item in document["features"]
        }

    def get(self, key: str) -> FeatureDefinition | None:
        return self._items.get(key)

    def all(self) -> Iterable[FeatureDefinition]:
        return self._items.values()

    def available_for(self, profile: str) -> Dict[str, FeatureDefinition]:
        level = PROFILE_ORDER.get(profile, PROFILE_ORDER["assisted"])
        return {
            key: item
            for key, item in self._items.items()
            if level >= PROFILE_ORDER.get(item.minimum_profile, 0)
        }
