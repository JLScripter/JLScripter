from __future__ import annotations

import time
import unittest
from pathlib import Path

from JLS_AI.core.engine import JLSAIEngine
from JLS_AI.tools.validate_data import validate_all
from JLS_AI.language.source_index import audit_data
import json


class DataAndPerformanceTests(unittest.TestCase):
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
