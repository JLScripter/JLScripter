"""Native JLShell -> real Registry CLI -> the same JLShell, including ConPTY."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packages"))
import test_packages as packages

RUNTIME_VERSION = "JLScript " + json.loads((packages.REPO / "installer/version.json").read_text(encoding="utf8"))["version"]
if os.name == "nt":
    from test_confirmation_windows import PtyProcess


class RegistryShell(unittest.TestCase):
    def setUp(self):
        self.fixture = packages.Packages()
        self.fixture.setUp()
        self.fixture.env.update({
            "JLS_REG_CONFIG": str(self.fixture.work / "connection.json"),
            "JLS_REG_CACHE": str(self.fixture.work / "registry-cache"),
            "JLS_REG_SERVER": "http://127.0.0.1:1",
            # The bridge must select its own runtime, not inherit this wrong path.
            "JLS_REG_JLS_PATH": str(self.fixture.work / "not-a-runtime.exe"),
        })
        self.fixture.env.pop("JLS_REG_TOKEN", None)
        self.fixture.env.pop("JLS_REGISTRY_HOME", None)

    def shell(self, source):
        result = subprocess.run([str(packages.JLS), "--no-color"], input=source,
                                cwd=self.fixture.project, env=self.fixture.env,
                                capture_output=True, text=True, encoding="utf8", timeout=20)
        output = result.stdout + result.stderr
        (self.fixture.work / "registry-shell.txt").write_text(output, encoding="utf8")
        self.assertEqual(result.returncode, 0, output)
        self.assertNotIn("JL003", output)
        return output

    def test_commands_and_alias_preserve_language_state(self):
        output = self.shell('va registryState = 42\njlsr --version --json\n'
                            'jls-registry help send\nmostrar(registryState)\n.exit\n')
        record = next(line for line in output.splitlines() if line.startswith('{"cli":'))
        self.assertEqual(json.loads(record)["jls"], RUNTIME_VERSION)
        self.assertIn("JLS Registry Help", output)
        self.assertIn("42", output.splitlines())
        self.assertNotIn("jls>", output)  # Redirected input has no interactive UI.

    def test_command_error_and_bad_quotes_return_to_prompt(self):
        output = self.shell('jlsr "not closed\njlsr invalid-command\n'
                            'mostrar("RECOVERY_" + "OK")\n.exit\n')
        self.assertIn("aspas nao finalizadas", output)
        self.assertIn("RECOVERY_OK", output)

    def test_missing_component_does_not_parse_as_language(self):
        self.fixture.env["JLS_REGISTRY_HOME"] = str(self.fixture.work / "missing")
        output = self.shell('jlsr\nmostrar("MISSING_" + "RECOVERY")\n.exit\n')
        self.assertIn("JLS Registry nao encontrado", output)
        self.assertIn("MISSING_RECOVERY", output)

    def test_missing_node_is_actionable(self):
        self.fixture.env["JLS_REGISTRY_NODE"] = str(self.fixture.work / "missing-node.exe")
        output = self.shell('jlsr\nmostrar("NODE_" + "RECOVERY")\n.exit\n')
        self.assertIn("Node.js 24", output)
        self.assertIn("NODE_RECOVERY", output)

    def test_unicode_component_and_quoted_arguments(self):
        component = self.fixture.work / "módulo Registry com espaços"
        for folder in ("cli", "shared"):
            shutil.copytree(packages.REPO / "jls-registrer" / folder, component / folder)
        self.fixture.env["JLS_REGISTRY_HOME"] = str(component)
        output = self.shell('jlsr help send\njlsr help "send & echo NO_SHELL_EXECUTION"\n'
                            'jlsr --version --json\n.exit\n')
        self.assertIn("JLS Registry Help", output)
        record = next(line for line in output.splitlines() if line.startswith('{"cli":'))
        self.assertEqual(json.loads(record)["jls"], RUNTIME_VERSION)
        self.assertNotIn("\nNO_SHELL_EXECUTION\n", output)

    def test_registry_identifier_is_not_a_command(self):
        output = self.shell('func jlsr() { return 73 }\nmostrar(jlsr())\n.exit\n')
        self.assertIn("73", output.splitlines())
        self.assertNotIn("JLS Registry Help", output)

    @unittest.skipUnless(os.name == "nt", "Windows ConPTY required")
    def test_menu_keyboard_quit_and_ctrl_c_return_to_same_shell(self):
        with PtyProcess([str(packages.JLS), "--no-color"], self.fixture) as child:
            child.expect("jls>")
            offset = child.send('va registryKept = 42\r')
            child.expect("jls>", offset)
            offset = child.send('jlsr\r')
            child.expect("Enter Selecionar", offset, timeout=25)
            child.expect(RUNTIME_VERSION, offset)
            offset = child.send('\x1b[B\x1b[B\x1b[B\r')
            child.expect("JLS Registry Settings", offset)
            offset = child.send('\x1b')
            child.expect("Conta: Não conectado", offset)
            child.expect("Enter Selecionar", offset)
            offset = child.send('q')
            child.expect("jls>", offset)
            offset = child.send('mostrar(registryKept)\r')
            child.expect("42", offset)
            child.expect("jls>", offset)
            offset = child.send('jls-regis\t --version\r')
            child.expect("Registry CLI: v0.2.0", offset, timeout=25)
            child.expect("jls>", offset)
            offset = child.send('jlsr\r')
            child.expect("Enter Selecionar", offset)
            offset = child.send('\x03')
            child.expect("jls>", offset)
            offset = child.send('mostrar("SAME_" + "JLSHELL")\r')
            child.expect("SAME_JLSHELL", offset)
            child.send('.exit\r')
            self.assertEqual(child.finish(), 0)


if __name__ == "__main__":
    unittest.main()
