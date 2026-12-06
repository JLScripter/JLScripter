"""Developer Engine V1 contracts through the real CLI, runtime and packaged PE."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
import unittest


ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get("JLS_TEST_EXE", ROOT / "build" / "jls.exe")).resolve()
ENV = os.environ | {"JLS_NO_UPDATE_CHECK": "1"}


class DeveloperEngineV1(unittest.TestCase):
    def run_jls(self, *args, cwd, expected=0):
        result = subprocess.run([str(EXE), "--no-color", *args], cwd=cwd,
                                text=True, encoding="utf8", capture_output=True,
                                timeout=45, env=ENV)
        self.assertEqual(result.returncode, expected,
                         f"command: {args}\nstdout:\n{result.stdout}\nstderr:\n{result.stderr}")
        return result

    def test_static_inspector_safe_fix_cli_registry_and_packaged_runtime(self):
        with tempfile.TemporaryDirectory(prefix="jls-developer-engine-") as directory:
            root = Path(directory)
            (root / "src").mkdir()
            (root / "tests").mkdir()
            (root / "tools").mkdir()
            (root / "jls.project").write_text(
                'name = "MeuTerminal"\nentry = "src/main.jls"\nversion = "1.0.0"\n'
                'device = "desktop"\ntarget = "windows-x64"\norientation = "landscape"\n', encoding="utf8")
            (root / "src" / "support.jls").write_text(
                'func saudacao() { retorne "Olá do JLScript!" }\n', encoding="utf8")
            (root / "src" / "main.jls").write_text(
                '''import "support.jls"
import #cli
va app = cli.criar({ nome: "MeuTerminal", versao: "1.0.0", modo: "comando" })
app.comando("ola", func() { mostrar(saudacao()) })
app.comando("status", func() { mostrar("Funcionando!") })
app.iniciar()
''', encoding="utf8")
            (root / "tools" / "registered.jls").write_text('mostrar("REGISTRY_OK")\n', encoding="utf8")
            (root / "tests" / "tool.test.jls").write_text(
                'import #test como teste\nteste("tool registrado", func() { teste.verdadeiro(true) })\n',
                encoding="utf8")

            # Static commands emit only their report; source output must not execute.
            static_source = root / "static-only.jls"
            static_source.write_text('mostrar("CHECK_MUST_NOT_RUN")\n', encoding="utf8")
            report = self.run_jls("check", str(static_source), "--deep", "--format", "json", cwd=root)
            self.assertNotIn("CHECK_MUST_NOT_RUN", report.stdout)
            self.assertTrue(json.loads(report.stdout)["staticOnly"])
            self.assertEqual(json.loads(self.run_jls("check", ".", "--deep", "--format", "json", cwd=root).stdout)["errors"], 0)
            tokens = json.loads(self.run_jls("inspect", str(static_source), "--tokens", cwd=root).stdout)
            self.assertEqual(tokens["files"][0]["tokens"][0]["type"], "MOSTRAR")
            self.assertIn("JL013", self.run_jls("explain", "JL013", cwd=root).stdout)

            # Exact-span fix must not touch comments or string content.
            fix = root / "fix.jls"
            fix.write_text('// #htpp comment\nmostrar("#htpp string")  \nimport #htpp  \n', encoding="utf8")
            before = fix.read_text(encoding="utf8")
            dry = json.loads(self.run_jls("fix", str(fix), "--dry-run", "--format", "json", cwd=root).stdout)
            self.assertGreaterEqual(dry["count"], 1)
            self.assertEqual(fix.read_text(encoding="utf8"), before)
            self.run_jls("fix", str(fix), "--apply", "--format", "json", cwd=root)
            fixed = fix.read_text(encoding="utf8")
            self.assertIn('// #htpp comment', fixed)
            self.assertIn('"#htpp string"', fixed)
            self.assertIn('import #http', fixed)

            # The command callback is deferred until the app command is requested.
            smoke = root / "cli-smoke.jls"
            smoke.write_text('''import #cli
import #test como teste
va app = cli.criar({ nome: "TesteCLI", versao: "1.0.0" })
va called = 0
app.comando("ola", func() { called++; mostrar("Olá!") })
teste.igual(called, 0)
va result = cli.testar(app, { comando: "ola", argumentos: [] })
teste.igual(result.codigo, 0)
teste.igual(result.saida, "Olá!\\n")
teste.igual(called, 1)
app.comando("somar").arg("a", { tipo: "int", obrigatorio: true }).arg("b", { tipo: "int", obrigatorio: true }).executar(func(ctx) { ctx.escrever(ctx.numero("a") + ctx.numero("b")); ctx.erro("stderr"); retorne 7 })
va sum = cli.testar(app, { comando: "somar", argumentos: ["2", "3"] })
teste.igual(sum.codigo, 7)
teste.igual(sum.saida, "5\\n")
teste.igual(sum.stderr, "stderr\\n")
mostrar("CLI_ENGINE_SMOKE_OK")
''', encoding="utf8")
            self.assertIn("CLI_ENGINE_SMOKE_OK", self.run_jls("run", str(smoke), cwd=root).stdout)

            # Persisted records are explicit, inspectable, and never discovered from arbitrary files.
            self.run_jls("cli", "register", "tool", "tools/registered.jls", "--description", "Registro", "--version", "1.0.0", "--arguments", "nenhum", cwd=root)
            self.assertIn("tool", self.run_jls("cli", "list", cwd=root).stdout)
            inspect = self.run_jls("cli", "inspect", "tool", cwd=root).stdout
            self.assertIn("REGISTRY_OK", (root / "tools" / "registered.jls").read_text(encoding="utf8"))
            self.assertIn('"staticOnly":true', inspect)
            self.assertIn("REGISTRY_OK", self.run_jls("cli", "run", "tool", cwd=root).stdout)
            self.assertIn("1 teste passou", self.run_jls("cli", "test", "tool", cwd=root).stdout)
            registry = json.loads((root / ".jls" / "cli-commands.json").read_text(encoding="utf8"))
            self.assertEqual(registry["commands"][0]["entry"], "tools/registered.jls")

            interpreted = self.run_jls("run", "src/main.jls", "--", "ola", cwd=root)
            self.assertEqual(interpreted.stdout.strip(), "Olá do JLScript!")
            artifact = root / "dist" / "terminal.exe"
            self.run_jls("build", "src/main.jls", "--target", "windows-x64", "--output", str(artifact), cwd=root)
            self.assertTrue(artifact.is_file())
            self.assertTrue((root / "dist" / "terminal.exe.app").is_file())
            self.assertTrue((root / "dist" / "terminal.exe.build.json").is_file())
            for command, output in (("ola", "Olá do JLScript!"), ("status", "Funcionando!")):
                result = subprocess.run([str(artifact), command], cwd=root / "dist", text=True,
                                        encoding="utf8", capture_output=True, timeout=45, env=ENV)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                self.assertEqual(result.stdout.strip(), output)

            # The child has exited, but Windows can briefly retain a handle to
            # the image. Retry only cleanup of this test-owned executable.
            deadline = time.monotonic() + 3
            while True:
                try:
                    artifact.unlink()
                    break
                except PermissionError as error:
                    if getattr(error, "winerror", None) not in (5, 32) or time.monotonic() >= deadline:
                        raise
                    time.sleep(0.05)

    def test_init_cli_template_contains_a_runnable_project_and_test(self):
        with tempfile.TemporaryDirectory(prefix="jls-init-cli-") as directory:
            root = Path(directory)
            self.run_jls("init", "cli", "MeuTerminal", cwd=root)
            project = root / "MeuTerminal"
            self.assertTrue((project / "src" / "main.jls").is_file())
            self.assertTrue((project / "src" / "commands").is_dir())
            self.assertTrue((project / "tests" / "cli.test.jls").is_file())
            self.assertIn("1 teste passou", self.run_jls("test", cwd=project).stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
