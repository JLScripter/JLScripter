"""Mostra fatos extraidos automaticamente do projeto e eventuais derivas."""

from __future__ import annotations

import json
import sys
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from JLS_AI.core.knowledge import KnowledgeBase
from JLS_AI.language.source_index import audit_data, extract_source_index


def main() -> int:
    base = Path(__file__).resolve().parents[1]
    project = base.parent
    index = extract_source_index(project)
    knowledge = KnowledgeBase(base / "data")
    report = {
        "project": str(project),
        "keywords": sorted(index.keywords),
        "builtins": sorted(index.builtins),
        "modules": sorted(index.modules),
        "error_codes": sorted(index.error_codes),
        "drift": audit_data(project, knowledge.documents),
    }
    print(json.dumps(report, ensure_ascii=False, indent=2))
    return 1 if report["drift"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
