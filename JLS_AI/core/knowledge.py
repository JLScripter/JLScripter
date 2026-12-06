"""Documentation retrieval only; never a source of conversational replies."""

import json
import re
import unicodedata
from pathlib import Path


class KnowledgeError(RuntimeError):
    pass


def normalize(value):
    return "".join(
        c
        for c in unicodedata.normalize("NFKD", value.casefold())
        if not unicodedata.combining(c)
    )


class KnowledgeBase:
    REQUIRED_JSON = ("syntax.json", "builtins.json", "libraries.json", "errors.json")
    REQUIRED_JSONL = ("examples.jsonl", "knowledge.jsonl")

    def __init__(self, data_dir=None):
        self.data_dir = data_dir or Path(__file__).resolve().parents[1] / "data"
        try:
            self.documents = {
                name: json.loads((self.data_dir / name).read_text(encoding="utf-8"))
                for name in self.REQUIRED_JSON
            }
            self.examples = self._lines("examples.jsonl")
            self.knowledge = self._lines("knowledge.jsonl")
        except (OSError, ValueError) as error:
            raise KnowledgeError(
                "Documentação JLScript indisponível ou inválida."
            ) from error
        self.error_index = {
            item["code"].upper(): item
            for item in self.documents["errors.json"]["errors"]
        }

    def _lines(self, name):
        path = self.data_dir / name
        if path.stat().st_size > 4 * 1024 * 1024:
            raise ValueError("Documentation size limit")
        return [
            json.loads(line)
            for line in path.read_text(encoding="utf-8").splitlines()
            if line.strip()
        ]

    def error(self, code):
        return self.error_index.get((code or "").upper())

    def retrieve(self, message):
        words = set(re.findall(r"[\w#]+", normalize(message)))
        selected = []
        for code in set(re.findall(r"\bJL\d{3}\b", message, re.I)):
            if self.error(code):
                selected.append(self.error(code))
        for library in self.documents["libraries.json"]["libraries"]:
            if any(
                normalize(name) in words or "#" + normalize(name) in words
                for name in library["resolver_names"]
            ):
                selected.append(
                    {
                        "module": library["id"],
                        "status": library.get("status"),
                        "members": library.get("members", [])[:60],
                    }
                )
        matches = []
        for item in self.knowledge:
            overlap = len(
                words & {normalize(str(key)) for key in item.get("keywords", [])}
            )
            if overlap:
                matches.append((overlap, item))
        for _, item in sorted(matches, key=lambda row: -row[0])[:3]:
            selected.append(
                {
                    "topic": item["topic"],
                    "description": item.get("description", "")[:1500],
                    "examples": item.get("examples", [])[:1],
                    "sources": item.get("sources", [])[:4],
                }
            )
        # Include concrete examples, not only prose descriptions.
        ranked = []
        for item in self.examples:
            code = item.get("code", "")
            if not isinstance(code, str) or len(code) > 1200:
                continue
            terms = set(re.findall(r"[\w#]+", normalize(" ".join([str(item.get("topic", "")), str(item.get("concept", "")), code]))))
            score = len(words & terms)
            if score:
                ranked.append((score, item))
        if ranked:
            best = sorted(ranked, key=lambda row: -row[0])[:2]
            selected = selected[:3] + [{"examples": [item["code"] for _, item in best]}]
        # Retrieval scores rank documents only; they never choose an answer or provider.
        return selected[:4]
