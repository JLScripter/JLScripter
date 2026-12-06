"""Real native runtime, assisted terminal, Unicode input and returned values."""
import os
from pathlib import Path
import subprocess
import sys
import unittest

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO))
sys.path.insert(0, str(REPO / "tests/integration/packages"))
import test_packages as packages
from test_confirmation_windows import PtyProcess
from JLS_AI.core.settings import SettingsManager


@unittest.skipUnless(os.name == "nt", "Windows ConPTY required")
class RuntimeInput(unittest.TestCase):
    def setUp(self):
        self.fixture = packages.Packages(methodName="runTest")
        self.fixture.setUp()
        self.fixture.env.update({
            "JLS_AI_PATH": str(REPO / "JLS_AI/main.py"),
            "JLS_EXECUTABLE": str(packages.JLS), "PYTHONIOENCODING": "utf-8",
            "JLS_AI_SESSION_DIR": str(self.fixture.work / "sessions"),
        })
        self.fixture.env.pop("JLS_EDITOR_INPUT_TOKEN", None)
        if os.environ.get("JLS_TEST_INSTALLED") == "1":
            self.fixture.env.pop("JLS_AI_PATH", None)
        settings = SettingsManager(Path(self.fixture.env["JLS_CONFIG_PATH"]), workspace_root=self.fixture.project)
        settings.set("read_file", "allow", confirmed=True)
        settings.set("execute", "allow", confirmed=True)
        self.script = self.fixture.project / "nome.jls"
        self.script.write_text((REPO / "tests/e2e/runtime/io/chat_return_value_test.jls").read_text(encoding="utf8"), encoding="utf8")

    def test_normal_terminal_returns_a_string(self):
        with PtyProcess([str(packages.JLS), "--no-color", "run", str(self.script)], self.fixture) as child:
            child.expect("Nome: ")
            child.send("João 🧪\r")
            child.expect("RETORNO=João 🧪")
            self.assertEqual(child.finish(), 0)
            self.assertIn("true", child.output())

    def test_user_function_return_not_replaced_by_builtin(self):
        source = REPO / "tests/e2e/runtime/functions/function_builtin_shadow_return_test.jls"
        result = subprocess.run([str(packages.JLS), "--no-color", "run", str(source)], capture_output=True,
                                encoding="utf8", timeout=10, env=self.fixture.env)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(result.stdout.splitlines(), ["11", "40", "12", "13"])
        output = self.fixture.work / "returned.exe"
        compiled = subprocess.run([str(packages.JLS), "--no-color", "build", str(source), "--output", str(output)],
                                  capture_output=True, encoding="utf8", timeout=40, env=self.fixture.env, cwd=REPO)
        self.assertEqual(compiled.returncode, 0, compiled.stdout + compiled.stderr)
        result = subprocess.run([str(output)], capture_output=True, encoding="utf8", timeout=10, env=self.fixture.env)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(result.stdout.splitlines(), ["11", "40", "12", "13"])

    def test_missing_assignment_has_an_actionable_diagnostic(self):
        self.script.write_text("va n chat('nome?')\nmostrar(n)\n", encoding="utf8")
        result = subprocess.run([str(packages.JLS), "--no-color", "run", str(self.script)], capture_output=True,
                                encoding="utf8", timeout=10, env=self.fixture.env)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("exige '='", result.stdout + result.stderr)

    def test_restricted_assistant_execution_keeps_unicode_stdin(self):
        with PtyProcess([str(packages.JLS),"ai","run",str(self.script)],self.fixture) as child:
            child.expect("Autorizar leitura e execução restrita");child.send("s\r")
            child.expect("Nome: ",timeout=15);child.send("João 🧪\r")
            child.expect("RETORNO=João 🧪",timeout=15)
            child.expect("Enviar esta saída real",timeout=15);child.send("n\r");self.assertEqual(child.finish(),0)

if __name__=="__main__":unittest.main()
