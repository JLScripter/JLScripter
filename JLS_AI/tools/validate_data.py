"""Valida schema basico, referencias e sincronismo com o fonte C++."""

from __future__ import annotations

import json
import sys
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any, Dict, List, Tuple

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from JLS_AI.core.knowledge import KnowledgeBase
from JLS_AI.language.source_index import audit_data


def _non_empty(value: Any) -> bool:
    return value is not None and value != "" and value != [] and value != {}


def validate_all(base_dir: Path) -> Tuple[List[str], Dict[str, int]]:
    data_dir = base_dir / "data"
    issues: List[str] = []
    try:
        knowledge = KnowledgeBase(data_dir)
    except Exception as error:
        return [str(error)], {}
    for locale in ("pt-BR.json", "en-US.json"):
        try:
            document = json.loads(
                (base_dir / "locales" / locale).read_text(encoding="utf-8")
            )
            if not document.get("acts") or not document.get("commands"):
                issues.append(f"locale incompleto: {locale}")
        except (OSError, ValueError) as error:
            issues.append(f"locale invalido {locale}: {error}")

    intent_ids = [item.get("id", "") for item in knowledge.intents]
    topic_ids = [item.get("topic", "") for item in knowledge.knowledge]
    example_ids = [item.get("id", "") for item in knowledge.examples]
    knowledge_ids = [item.get("id", "") for item in knowledge.knowledge]
    error_codes = [
        item.get("code", "")
        for item in knowledge.documents["errors.json"].get("errors", [])
    ]
    semantic_token_ids = [
        item.get("id", "")
        for item in knowledge.documents["tokens.json"].get("tokens", [])
    ]
    semantic_names = {
        item.get("semantic", "")
        for item in knowledge.documents["tokens.json"].get("tokens", [])
    }
    rule_ids = [item.get("id", "") for item in knowledge.rules]
    commands = knowledge.documents["commands.json"].get("commands", [])
    command_ids = [item.get("id", "") for item in commands]
    command_names = [name for item in commands for name in item.get("names", [])]
    features = knowledge.documents["features.json"].get("features", [])
    feature_ids = [item.get("id", "") for item in features]
    feature_keys = [item.get("key", "") for item in features]
    acts = knowledge.documents["conversation_acts.json"].get("acts", [])
    act_ids = [item.get("id", "") for item in acts]

    for label, values in (
        ("intent", intent_ids),
        ("topic", topic_ids),
        ("example id", example_ids),
        ("knowledge id", knowledge_ids),
        ("error code", error_codes),
        ("semantic token id", semantic_token_ids),
        ("rule id", rule_ids),
        ("command id", command_ids),
        ("command name", command_names),
        ("feature id", feature_ids),
        ("feature key", feature_keys),
        ("conversation act", act_ids),
    ):
        for value, count in Counter(values).items():
            if not value:
                issues.append(f"{label}: entrada vazia")
            elif count > 1:
                issues.append(f"{label}: duplicado: {value}")

    valid_handlers = {"session", "status", "code", "file", "knowledge", "config", "feature", "help", "inspect"}
    for command in commands:
        if command.get("handler") not in valid_handlers:
            issues.append(f"{command.get('id')}: handler desconhecido")
        if not command.get("names") or any(not name.startswith(".") for name in command.get("names", [])):
            issues.append(f"{command.get('id')}: aliases invalidos")
        if command.get("handler") == "feature" and command.get("feature") not in set(feature_keys):
            issues.append(f"{command.get('id')}: feature inexistente")
    for act in acts:
        if not act.get("patterns"):
            issues.append(f"{act.get('id')}: ato sem patterns")

    patterns: Dict[str, List[str]] = defaultdict(list)
    for intent in knowledge.intents:
        if not intent.get("patterns"):
            issues.append(f"intent sem patterns: {intent.get('id')}")
        for pattern in intent.get("patterns", []):
            patterns[pattern.casefold()].append(intent.get("id", ""))
    for pattern, owners in patterns.items():
        if len(set(owners)) > 1:
            issues.append(
                f"conflito de intent: pattern '{pattern}' em {', '.join(owners)}"
            )

    responses = knowledge.responses
    for required in (
        "saudacao",
        "despedida",
        "agradecimento",
        "fora_dominio",
        "fallback",
        "fallback_codigo",
    ):
        values = responses.get(required)
        if not values or any(not str(value).strip() for value in values):
            issues.append(f"resposta vazia ou ausente: {required}")

    topic_set = set(topic_ids)
    for item in knowledge.examples:
        if item.get("topic") not in topic_set:
            issues.append(
                f"examples.jsonl:{item.get('id')}: topic inexistente: {item.get('topic')}"
            )
        if not _non_empty(item.get("code")):
            issues.append(f"examples.jsonl:{item.get('id')}: codigo vazio")
        if not item.get("concept"):
            issues.append(f"examples.jsonl:{item.get('id')}: concept ausente")
    for item in knowledge.knowledge:
        if not _non_empty(item.get("description")):
            issues.append(f"knowledge.jsonl:{item.get('id')}: descricao vazia")
        if not item.get("sources"):
            issues.append(f"knowledge.jsonl:{item.get('id')}: fonte vazia")
    for item in knowledge.documents["errors.json"].get("errors", []):
        if item.get("topic") not in topic_set:
            issues.append(
                f"errors.json:{item.get('code')}: topic inexistente: {item.get('topic')}"
            )

    project_root = base_dir.parent
    for collection in (knowledge.knowledge, knowledge.examples):
        for item in collection:
            references = item.get("sources", [item.get("provenance")])
            for reference in filter(None, references):
                if not (project_root / reference).exists():
                    issues.append(f"{item.get('id')}: fonte inexistente: {reference}")

    try:
        issues.extend(audit_data(project_root, knowledge.documents))
    except OSError as error:
        issues.append(f"auditoria do fonte falhou: {error}")

    valid_contexts = {
        "CODE", "CODE_BLOCK", "CODE_FRAGMENT", "STRING_LITERAL",
        "STRING_FRAGMENT", "DIAGNOSTIC", "PENDING_CODE_INPUT",
        "POSSIBLE_SYNTAX_ERROR", "REFERENCE_RESOLVED", "CONVERSATION_CONTEXT",
    }
    for rule in knowledge.rules:
        references = set(rule.get("requires", [])) | set(rule.get("requires_any", [])) | set(rule.get("forbids", []))
        unknown = references - semantic_names
        if unknown:
            issues.append(f"{rule.get('id')}: tokens semanticos inexistentes: {', '.join(sorted(unknown))}")
        context_references = set(rule.get("negative_contexts", [])) | set(rule.get("positive_contexts", [])) | set(rule.get("context_boosts", {}))
        invalid_contexts = context_references - valid_contexts
        if invalid_contexts:
            issues.append(f"{rule.get('id')}: contextos inexistentes: {', '.join(sorted(invalid_contexts))}")

    required_concepts = {
        "va", "let", "ins", "func", "if", "else", "else_if", "for",
        "while", "switch", "case", "lista", "objeto", "import", "api",
        "builtin", "erro",
    }
    concept_counts = Counter(str(item.get("concept", "")) for item in knowledge.examples)
    for concept in sorted(required_concepts):
        if concept_counts[concept] < 10:
            issues.append(f"conceito {concept}: apenas {concept_counts[concept]} exemplos; minimo 10")

    summary = {
        "intents": len(intent_ids),
        "knowledge_entries": len(knowledge_ids),
        "examples": len(example_ids),
        "errors": len(error_codes),
        "builtins": len(knowledge.documents["builtins.json"].get("functions", [])),
        "libraries": len(knowledge.documents["libraries.json"].get("libraries", [])),
        "semantic_tokens": len(semantic_token_ids),
        "rules": len(rule_ids),
        "topics": len(topic_ids),
        "example_concepts": len([name for name in concept_counts if name]),
        "commands": len(command_ids),
        "command_aliases": len(command_names),
        "features": len(feature_ids),
        "conversation_acts": len(act_ids),
        "issues": len(issues),
    }
    return issues, summary


def main() -> int:
    base = Path(__file__).resolve().parents[1]
    issues, summary = validate_all(base)
    print(json.dumps(summary, ensure_ascii=False, indent=2))
    for issue in issues:
        print(f"[erro] {issue}")
    return 1 if issues else 0


if __name__ == "__main__":
    raise SystemExit(main())
