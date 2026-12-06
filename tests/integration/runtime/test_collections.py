"""Real CLI coverage of collection contracts, aliases and uncaught diagnostics."""
import os
import re
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
JLS = Path(os.environ.get("JLS_TEST_EXE", ROOT / "build" / "jls.exe"))


class CollectionRuntimeTests(unittest.TestCase):
    def run_script(self, path):
        return subprocess.run([str(JLS), "--no-color", "run", str(path)], cwd=ROOT,
                              capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=40)

    def test_contracts_and_aliases(self):
        for name in ("lists", "objects", "semantics", "errors"):
            with self.subTest(script=name):
                result = self.run_script(ROOT / "tests" / "e2e" / "runtime" / "collections" / (name + ".jls"))
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                self.assertIn("COLLECTIONS_" + name.upper() + "_OK", result.stdout)
                if name in ("lists", "objects"):
                    kind = "LISTA" if name == "lists" else "OBJECT"
                    contracts = (ROOT / "src/runtime/collections/collection_methods.def").read_text(encoding="utf8")
                    names = {name for pair in re.findall(r'^JLS_METHOD\(' + kind + r',\s*\w+,\s*"([^"]+)",\s*"([^"]+)"', contracts, re.M) for name in pair}
                    actual = re.findall(r'OK ' + kind + r'\.([^\r\n]+)', result.stdout)
                    self.assertEqual(set(actual), names)
                    self.assertEqual(len(actual), len(names))

    def test_uncaught_errors_return_failure_without_crashing(self):
        cases = [('[1].get(100)', 'JL013', 'ListIndexError'),
                 ('[1,"bad"].sum()', 'JL004', 'ListTypeError'),
                 ('[].map(1)', 'JL004', 'CallbackError'),
                 ('va o={}; o.freeze(); o.x=1', 'JL004', 'FrozenObjectError'),
                 ('va o={}; mostrar(o["missing"])', 'JL013', 'ObjectKeyError'),
                 ('va o={}; o.setPath("a..b",1)', 'JL013', 'ObjectPathError')]
        with tempfile.TemporaryDirectory(prefix="jls-collections-") as directory:
            script = Path(directory) / "invalid.jls"
            for source, code, category in cases:
                with self.subTest(category=category):
                    script.write_text(source, encoding="utf-8")
                    result = self.run_script(script)
                    self.assertIn(result.returncode, (1, 2), result.stdout + result.stderr)
                    self.assertIn(code, result.stdout + result.stderr)
                    self.assertIn(category, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
