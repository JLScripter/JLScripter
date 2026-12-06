"""Real style parser/schema checks for unquoted CSS hex colors."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get("JLS_TEST_EXE", ROOT / "build/jls.exe"))


class StyleColors(unittest.TestCase):
    def run_source(self, source):
        with tempfile.TemporaryDirectory(prefix="jls-color-") as directory:
            script = Path(directory) / "color.jls"
            script.write_text(source, encoding="utf8")
            return subprocess.run(
                [str(EXE), "--no-color", "run", str(script)],
                cwd=ROOT,
                env=os.environ | {"JLS_NO_UPDATE_CHECK": "1"},
                text=True,
                encoding="utf8",
                capture_output=True,
                timeout=15,
            )

    def test_unquoted_hex_color_forms(self):
        for color in ("#fff", "#ffff", "#123456", "#12ab56", "#12345678"):
            with self.subTest(color=color):
                result = self.run_source(
                    f'import #style\nva tema = style({{ color: {color} }})\nmostrar("COLOR_OK")'
                )
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                self.assertIn("COLOR_OK", result.stdout)

    def test_portuguese_alias_and_invalid_hex_diagnostic(self):
        valid = self.run_source('import #style\nva tema = style({ cor: #a1b2c3 })\nmostrar("COLOR_OK")')
        self.assertEqual(valid.returncode, 0, valid.stdout + valid.stderr)
        self.assertIn("COLOR_OK", valid.stdout)

        invalid = self.run_source('import #style\nva tema = style({ cor: #ggg })')
        output = invalid.stdout + invalid.stderr
        self.assertNotEqual(invalid.returncode, 0, output)
        self.assertIn("StyleColorError", output)
        self.assertNotIn("VariableNotFound", output)

    def test_hash_module_import_is_unchanged(self):
        result = self.run_source('import #math\nmostrar(math.raiz(81))')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("9", result.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
