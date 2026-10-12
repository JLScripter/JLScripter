from __future__ import annotations

import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from JLS_AI.language.analyzer import JLSAnalyzer
from JLS_AI.language.formatter import JLSFormatter


class LanguageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.project = Path(__file__).resolve().parents[2]
        cls.ai_root = Path(__file__).resolve().parents[1]
        configured = os.environ.get("JLS_EXECUTABLE")
        cls.executable = Path(configured).resolve() if configured else cls.project / "bin" / "jls.exe"
        cls.analyzer = JLSAnalyzer(cls.executable)

    def test_finds_runtime_in_bin_and_supports_legacy_layout(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            project = Path(directory)
            source = project / "examples" / "nested" / "program.jls"
            source.parent.mkdir(parents=True)
            filename = "jls.exe" if os.name == "nt" else "jls"
            legacy = project / filename
            legacy.touch()
            runtime = project / "bin" / filename
            runtime.parent.mkdir()
            with patch.dict(os.environ, {"JLS_EXECUTABLE": ""}), patch(
                "JLS_AI.language.analyzer.shutil.which", return_value=None
            ):
                analyzer = JLSAnalyzer()
                self.assertEqual(analyzer._find_executable(source), legacy)
                runtime.touch()
                self.assertEqual(analyzer._find_executable(source), runtime)

    def test_extracts_context_symbols(self) -> None:
        result = self.analyzer.analyze_code("import #math\nva total = 0\nfunc soma(a,b){ retorne a+b }")
        self.assertEqual(result.symbols.variables, ["total"])
        self.assertEqual(result.symbols.functions, ["soma"])
        self.assertEqual(result.symbols.imports, ["#math"])

    def test_bilingual_return_and_composed_import_context(self) -> None:
        from JLS_AI.language.code_detector import CodeDetector

        self.assertTrue(CodeDetector().detect("return 42").has_code)
        self.assertTrue(self.analyzer.analyze_code("return 42").has_code)
        result = self.analyzer.analyze_code(
            'import [#file as files, #audio como som]\n'
            'func answer() { return 42 }\nshow(answer())\n'
            '// import #whatsapp\nva example = "import #database"'
        )
        self.assertEqual(result.symbols.imports, ["#file", "#audio"])
        self.assertEqual(result.symbols.functions, ["answer"])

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
