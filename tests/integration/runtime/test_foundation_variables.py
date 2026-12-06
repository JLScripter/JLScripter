"""Variable aliases through the real lexer, parser and runtime; entirely local."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get("JLS_TEST_EXE", ROOT / "build/jls.exe"))


class Variables(unittest.TestCase):
    def execute(self, code, expected, success=True):
        with tempfile.TemporaryDirectory(prefix="jls-variables-") as directory:
            script = Path(directory) / "variables.jls"
            script.write_text(code, encoding="utf8")
            result = subprocess.run([str(EXE), "--no-color", "run", str(script)],
                capture_output=True, timeout=20, cwd=directory,
                env=os.environ | {"JLS_NO_UPDATE_CHECK": "1"})
            output = (result.stdout + result.stderr).decode("utf8").replace("\r\n", "\n")
            self.assertEqual(result.returncode, 0 if success else 1, output)
            if success:
                self.assertEqual(output.strip(), expected)
            else:
                self.assertIn(expected, output)

    def test_all_aliases_together(self):
        self.execute('va a=10\nlet b=20\nins c=30\nmostrar(a)\nmostrar(b)\nmostrar(c)', "10\n20\n30")


CASES = {
    "primitives": ('{kw} text="Lucas"\n{kw} number=10\n{kw} active=true\nmostrar(text)\nmostrar(number)\nmostrar(active)', 'Lucas\n10\ntrue', True),
    "function_return": ('func answer() {{ retorne 42 }}\n{kw} value=answer()\nmostrar(value)', '42', True),
    "module_return": ('import #calc como math\n{kw} value=math.raiz(81)\nmostrar(value)', '9', True),
    "native_return": ('{kw} value=str(42)\nmostrar(value == "42")', 'true', True),
    "condition": ('{kw} value="ok"\nse(value == "ok") {{ mostrar("ok") }}', 'ok', True),
    "loop": ('para({kw} i=0; i<3; i++) {{ mostrar(i) }}', '0\n1\n2', True),
    "closure": ('func factory() {{ {kw} value=42\nretorne func() {{ retorne value }} }}\n{kw} result=factory()\nmostrar(result())', '42', True),
    "function_scope": ('func answer() {{ {kw} local=42\nretorne local }}\nmostrar(answer())\nmostrar(local)', 'JL001', False),
    # Existing JLScript blocks share their enclosing function/global scope.
    "block_scope": ('se(true) {{ {kw} local=42\nmostrar(local) }}\nmostrar(local)', '42\n42', True),
    "assignment": ('{kw} value=1\nvalue=2\nmostrar(value)', '2', True),
}


def case(keyword, code, expected, success):
    def test(self):
        self.execute(code.format(kw=keyword), expected, success)
    return test


for keyword in ("va", "let", "ins"):
    for name, (code, expected, success) in CASES.items():
        setattr(Variables, f"test_{keyword}_{name}", case(keyword, code, expected, success))


if __name__ == "__main__":
    unittest.main(verbosity=2)
