"""Validate only source-backed documentation used by Cloud context."""
import json
import re
import sys
from pathlib import Path
if __package__ in(None, ""):sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from JLS_AI.core.knowledge import KnowledgeBase
from JLS_AI.language.source_index import audit_data

SUPPORTED_LANGUAGES = {
    "jls",
    "javascript",
    "typescript",
    "python",
    "cpp",
    "html",
    "css",
    "jsx",
}

def _validate_language_documents(base_dir):
    issues = []
    data_dir = base_dir / "data"
    for language in SUPPORTED_LANGUAGES:
        if language == "jls":
            continue  # covered by KnowledgeBase + source_index audit
        filename = f"lang_{language}.json"
        path = data_dir / filename
        if not path.exists():
            issues.append(f"{language}: arquivo ausente ({filename}).")
            continue
        try:
            document = json.loads(path.read_text(encoding = "utf-8"))
        except (OSError, ValueError) as error:
            issues.append(f"{language}: JSON inválido ({error}).")
            continue
        if document.get("id") not in SUPPORTED_LANGUAGES:
            issues.append(f"{language}: id fora do conjunto suportado.")
        if not document.get("summary"):
            issues.append(f"{language}: summary ausente.")
        if not document.get("builtins"):
            issues.append(f"{language}: lista de builtins vazia.")
        for builtin in document.get("builtins", []):
            name = builtin.get("name", "")
            if not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9_.<>:()/\- ,]+", name):
                issues.append(f"{language}: builtin com nome inválido {name!r}.")
        if not document.get("syntax") and not document.get("idioms"):
            issues.append(f"{language}: sem syntax nem idioms registrados.")
    return issues

def validate_all(base_dir):
    try:
        knowledge = KnowledgeBase(base_dir / "data")
        project = base_dir.parent
        issues = audit_data(project, knowledge.documents) if (project / "src").is_dir() else[]
        issues.extend(_validate_language_documents(base_dir))
        return issues, {"documents":len(knowledge.documents), "examples":len(knowledge.examples), "knowledge":len(knowledge.knowledge), "languages":len(SUPPORTED_LANGUAGES)}
    except (OSError, ValueError, RuntimeError) as error:return[str(error)], {}

if __name__ == "__main__":
    issues, summary = validate_all(Path(__file__).resolve().parents[1]);print(json.dumps({"summary":summary, "issues":issues}, ensure_ascii = False));raise SystemExit(bool(issues))
