from __future__ import annotations

import time
import unittest
from copy import deepcopy
from pathlib import Path
from unittest.mock import patch

from JLS_AI.core.engine import JLSAIEngine
from JLS_AI.tools.validate_data import validate_all
from JLS_AI.language.source_index import audit_data, extract_source_index
import json


class DataAndPerformanceTests(unittest.TestCase):
    def test_source_index_reads_registry_aliases_and_excludes_globals(self) -> None:
        project = Path(__file__).resolve().parents[2]
        index = extract_source_index(project)
        self.assertEqual(len(index.modules), 28)
        self.assertTrue({"compiler", "compilador", "math", "system", "thread"} <= index.modules)
        self.assertFalse({"time", "tempo"} & index.modules)
        self.assertTrue({"try", "catch", "finally", "tente", "capture", "finalmente"} <= index.keywords)

    def test_source_index_detects_registration_drift_without_old_resolver_table(self) -> None:
        project = Path(__file__).resolve().parents[2]
        original_read = Path.read_text

        def changed_source(path: Path, *args, **kwargs) -> str:
            text = original_read(path, *args, **kwargs)
            if path == project / "src/runtime/modules/official_modules.cpp":
                text = text.replace('{"math", MathModule::criar}', '{"math_future", MathModule::criar}')
                text = text.replace('{"compilador"}', '{"compilador_future"}')
                text += '\n// registry.registrar("phantom", {}, [] { return make(); });\n'
            return text

        with patch.object(Path, "read_text", changed_source):
            index = extract_source_index(project)
        self.assertTrue({"math_future", "compilador_future"} <= index.modules)
        self.assertFalse({"math", "compilador", "phantom", "time", "tempo"} & index.modules)

    def test_audit_still_reports_missing_and_extra_catalog_entries(self) -> None:
        base = Path(__file__).resolve().parents[1]
        documents = {
            name: json.loads((base / "data" / name).read_text(encoding="utf-8"))
            for name in ("syntax.json", "builtins.json", "libraries.json", "errors.json")
        }
        changed = deepcopy(documents)
        changed["syntax.json"]["keywords"] = [
            entry for entry in changed["syntax.json"]["keywords"] if entry["lexeme"] != "try"
        ]
        changed["syntax.json"]["keywords"].append({"lexeme": "invented_keyword"})
        changed["libraries.json"]["libraries"] = [
            entry for entry in changed["libraries.json"]["libraries"] if entry["id"] != "compilador"
        ]
        changed["libraries.json"]["libraries"].append({"id": "time", "resolver_names": ["time"]})
        issues = audit_data(base.parent, changed)
        self.assertIn("keywords: ausentes nos dados: try", issues)
        self.assertIn("keywords: nao encontrados no fonte: invented_keyword", issues)
        self.assertIn("modules: ausentes nos dados: compilador", issues)
        self.assertIn("modules: nao encontrados no fonte: time", issues)

    def test_each_official_module_has_its_own_catalog_entry(self) -> None:
        base = Path(__file__).resolve().parents[1]
        data_dir = base / "data"
        names = (
            "syntax.json", "builtins.json", "libraries.json", "errors.json"
        )
        documents = {
            name: json.loads((data_dir / name).read_text(encoding="utf-8"))
            for name in names
        }
        self.assertEqual(audit_data(base.parent, documents), [])
        entries = documents["libraries.json"]["libraries"]
        self.assertEqual(len(entries), 28)
        self.assertEqual(
            {item["id"] for item in entries},
            {item["resolver_names"][0] for item in entries},
        )

    def test_dataset_is_valid_and_synced(self) -> None:
        base = Path(__file__).resolve().parents[1]
        issues, summary = validate_all(base)
        self.assertEqual(issues, [], "\n".join(issues))
        self.assertGreaterEqual(summary["intents"], 29)
        self.assertGreaterEqual(summary["knowledge_entries"], 25)
        self.assertGreaterEqual(summary["examples"], 15)

    def test_loaded_engine_is_light_for_repeated_queries(self) -> None:
        engine = JLSAIEngine(persist_memory=False)
        queries = ["oi", "como faz for?", "pra que serve ins?", "mostrar(\"oi\")", "qual capital da Franca?"]
        started = time.perf_counter()
        for index in range(250):
            engine.process(queries[index % len(queries)])
        elapsed = time.perf_counter() - started
        self.assertLess(elapsed, 3.0, f"250 consultas levaram {elapsed:.3f}s")


if __name__ == "__main__":
    unittest.main()
