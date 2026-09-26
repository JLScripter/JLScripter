"""Carregamento unico e indexacao da base JSON/JSONL."""

from __future__ import annotations

import json
from pathlib import Path
from typing import Any, Dict, Iterable, List, Optional, Tuple

from .scoring import score_topic


class KnowledgeError(RuntimeError):
    pass


class KnowledgeBase:
    REQUIRED_JSON = (
        "intents.json",
        "responses.json",
        "abbreviations.json",
        "syntax.json",
        "builtins.json",
        "libraries.json",
        "errors.json",
        "tokens.json",
        "ui.json",
        "response_parts.json",
        "commands.json",
        "features.json",
        "conversation_acts.json",
    )
    REQUIRED_JSONL = ("examples.jsonl", "knowledge.jsonl", "rules.jsonl")

    def __init__(self, data_dir: Optional[Path] = None):
        self.data_dir = data_dir or Path(__file__).resolve().parents[1] / "data"
        self.documents: Dict[str, Any] = {}
        self.examples: List[Dict[str, Any]] = []
        self.knowledge: List[Dict[str, Any]] = []
        self.rules: List[Dict[str, Any]] = []
        self._load()
        self.error_index = {
            item["code"].upper(): item
            for item in self.documents["errors.json"]["errors"]
        }
        self.topic_index = {item["topic"]: item for item in self.knowledge}

    def _load(self) -> None:
        for name in self.REQUIRED_JSON:
            try:
                self.documents[name] = json.loads(
                    (self.data_dir / name).read_text(encoding="utf-8")
                )
            except (OSError, ValueError) as error:
                raise KnowledgeError(
                    f"Nao foi possivel carregar {name}: {error}"
                ) from error
        for name, target in (
            ("examples.jsonl", self.examples),
            ("knowledge.jsonl", self.knowledge),
            ("rules.jsonl", self.rules),
        ):
            try:
                with (self.data_dir / name).open(encoding="utf-8") as stream:
                    for line_number, line in enumerate(stream, 1):
                        if line.strip():
                            target.append(json.loads(line))
            except (OSError, ValueError) as error:
                raise KnowledgeError(
                    f"Nao foi possivel carregar {name}: {error}"
                ) from error

    @property
    def intents(self) -> List[Dict[str, Any]]:
        return self.documents["intents.json"]["intents"]

    @property
    def responses(self) -> Dict[str, List[str]]:
        return self.documents["responses.json"]["responses"]

    @property
    def abbreviations(self) -> Dict[str, str]:
        return self.documents["abbreviations.json"]["abbreviations"]

    @property
    def semantic_tokens(self) -> Dict[str, Any]:
        return self.documents["tokens.json"]

    @property
    def ui(self) -> Dict[str, Any]:
        return self.documents["ui.json"]

    def error(self, code: Optional[str]) -> Optional[Dict[str, Any]]:
        return self.error_index.get((code or "").upper())

    def topic(self, name: Optional[str]) -> Optional[Dict[str, Any]]:
        return self.topic_index.get(name or "")

    def detect_topic(
        self, normalized_text: str, code_text: str = ""
    ) -> Tuple[Optional[str], float, List[str]]:
        scored = []
        for entry in self.knowledge:
            score, reasons = score_topic(entry, normalized_text, code_text)
            if score:
                scored.append((score, entry["topic"], reasons))
        if not scored:
            return None, 0.0, []
        scored.sort(key=lambda item: (-item[0], item[1]))
        return scored[0][1], round(scored[0][0], 4), scored[0][2]

    def response_variation(self, key: str, seed: str) -> Optional[str]:
        choices = self.responses.get(key, [])
        if not choices:
            return None
        # Estavel para a mesma pergunta, variado entre perguntas, sem estado global aleatorio.
        index = sum(seed.encode("utf-8", "replace")) % len(choices)
        return choices[index]

    def all_ids(self) -> Iterable[str]:
        for collection in (self.examples, self.knowledge):
            for item in collection:
                yield item.get("id", "")
