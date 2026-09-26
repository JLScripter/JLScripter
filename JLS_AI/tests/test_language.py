from __future__ import annotations

import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

from JLS_AI.language.analyzer import JLSAnalyzer
from JLS_AI.language.formatter import JLSFormatter


class LanguageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.project = Path(__file__).resolve().parents[2]
        cls.ai_root = Path(__file__).resolve().parents[1]
        configured = os.environ.get("JLS_EXECUTABLE")
        cls.executable = Path(configured).resolve() if configured else cls.project / "jls.exe"
        cls.analyzer = JLSAnalyzer(cls.executable)

    def test_extracts_context_symbols(self) -> None:
        result = self.analyzer.analyze_code("import #math\nva total = 0\nfunc soma(a,b){ retorne a+b }")
        self.assertEqual(result.symbols.variables, ["total"])
        self.assertEqual(result.symbols.functions, ["soma"])
        self.assertEqual(result.symbols.imports, ["#math"])

    def test_analyzes_only_authorized_jls(self) -> None:
        result = self.analyzer.analyze_file(self.project / "examples" / "loops.jls", self.project)
        self.assertTrue(result.official_validation, result.validator_output)
        with self.assertRaises(ValueError):
            self.analyzer.analyze_file(self.project / "README.md", self.project)

    def test_all_dataset_examples_validate_with_official_parser(self) -> None:
        with (self.ai_root / "data" / "examples.jsonl").open(encoding="utf-8") as stream:
            examples = [json.loads(line) for line in stream if line.strip()]
        cache = self.project / ".jls-cache"
        cache.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="jls-ai-examples-", dir=cache) as directory:
            for example in examples:
                with self.subTest(example=example["id"]):
                    source = Path(directory) / f"{example['id']}.jls"
                    source.write_text(example["code"], encoding="utf-8")
                    process = subprocess.run(
                        [str(self.executable), "--no-color", "lint", str(source)],
                        cwd=self.project,
                        capture_output=True,
                        text=True,
                        encoding="utf-8",
                        errors="replace",
                        timeout=10,
                        check=False,
                    )
                    expected_valid = bool(example.get("expected_valid", True))
                    self.assertEqual(
                        process.returncode == 0,
                        expected_valid,
                        process.stdout + process.stderr,
                    )

    def test_formatter_is_conservative(self) -> None:
        source = "se (true) {\nmostrar(\"{ nao muda }\")   \n}"
        expected = "se (true) {\n    mostrar(\"{ nao muda }\")\n}"
        self.assertEqual(JLSFormatter().format(source), expected)


if __name__ == "__main__":
    unittest.main()
