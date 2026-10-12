"""Real native jls -> Python TUI -> config -> AI run, through Windows ConPTY."""

import json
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
from JLS_AI.core.context import SessionStore, ShortMemory


@unittest.skipUnless(os.name == "nt", "Real Windows console only")
class AISettingsConsole(unittest.TestCase):
    def setUp(self):
        self.fixture = packages.Packages(methodName="runTest")
        self.fixture.setUp()
        self.fixture.env.update({"JLS_AI_PATH": str(REPO / "JLS_AI/main.py"),
                                 "PYTHONIOENCODING": "utf-8", "PYTHONDONTWRITEBYTECODE": "1",
                                 "JLS_EXECUTABLE": str(packages.JLS),
                                 "JLS_AI_SESSION_DIR": str(self.fixture.work / "sessions")})
        if os.environ.get("JLS_TEST_INSTALLED") == "1":
            self.fixture.env.pop("JLS_AI_PATH", None)
        self.config = Path(self.fixture.env["JLS_CONFIG_PATH"])

    def launch(self, *args):
        return PtyProcess([str(packages.JLS), *args], self.fixture)

    def run_jls(self, *args, ok=True):
        result = subprocess.run([str(packages.JLS), "--no-color", *args],
                                capture_output=True, encoding="utf-8", errors="replace",
                                env=self.fixture.env, cwd=self.fixture.project, timeout=25)
        (self.fixture.work / "ai-output.txt").write_text(result.stdout + result.stderr, encoding="utf-8")
        if ok:
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        else:
            self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        return result

    def settings(self):
        return SettingsManager(self.config, workspace_root=self.fixture.project)

    def search(self, child, term, marker):
        offset = child.send("/")
        child.expect("Buscar opção", offset=offset)
        offset = child.send(term + "\r")
        child.expect(marker, offset=offset)

    def accept(self, child):
        offset = child.send("\x1b[A\r")  # N -> Y, then explicit Enter.
        return offset

    def test_arrow_space_escape_and_no_input_hang(self):
        with self.launch("config") as child:
            child.expect("JLS AI config")
            self.search(child, "entity_memory", "Entidades da conversa")
            child.send("\r")
            child.expect("Desligado")
            child.send("\x1b[B ")
            child.expect("Salvo: entity_memory")
            child.send("\x1b")
            child.expect("Entidades da conversa")
            child.send("q")
            self.assertEqual(child.finish(), 0)
        self.assertFalse(self.settings().get("entity_memory"))

    def test_permission_enter_defaults_no_then_confirm_and_run_real_jls(self):
        source = self.fixture.project / "main.jls"
        source.write_text('va nome = "config-real"\nmostrar(nome)\n', encoding="utf-8")
        rejected = self.run_jls("ai", f'.run "{source}"', ok=False)
        # Transport successful, command denied; no output from the actual program.
        self.assertIn("aguardando autorização", rejected.stdout)
        self.assertNotIn("Saída: >> config-real", rejected.stdout)
        with self.launch("config") as child:
            child.expect("JLS AI config")
            self.search(child, "read_file", "Ler arquivo .jls")
            child.send("\r\x1b[B\r")  # Ask -> Allow opens a separate confirmation.
            child.expect("Confirmação")
            child.send("\r")
            child.expect("Cancelado. Nada foi alterado.")
            self.assertEqual(self.settings().get("read_file"), "ask")
            offset = child.send("\r")
            child.expect("Confirmação", offset=offset)
            self.accept(child)
            child.expect("Salvo: read_file")
            self.search(child, "execute", "Executar código/testes")
            offset = child.send("\r\x1b[B\r")
            child.expect("Confirmação", offset=offset)
            self.accept(child)
            child.expect("Salvo: execute")
            child.send("q")
            self.assertEqual(child.finish(), 0)
        self.assertEqual(self.settings().get("execute"), "allow")
        executed = self.run_jls("ai", f'.run "{source}"')
        self.assertIn("config-real", executed.stdout)
        self.assertNotIn("aguardando autorização", executed.stdout)

    def test_session_grant_disappears_after_menu_exit(self):
        with self.launch("config") as child:
            child.expect("JLS AI config")
            child.send("s")
            self.search(child, "execute", "Executar código/testes")
            child.send("\r\x1b[B\r")
            child.expect("Confirmação")
            self.accept(child)
            child.expect("Salvo: execute (session)")
            child.send("q")
            self.assertEqual(child.finish(), 0)
        self.assertEqual(self.settings().get("execute"), "ask")
        self.assertFalse(self.config.exists())

    def test_project_language_is_consumed_by_real_ai_and_export_no_secrets(self):
        with self.launch("config") as child:
            child.expect("JLS AI config")
            child.send("p")
            self.search(child, "language", "Idioma")
            child.send("\r\x1b[B\x1b[B\r")  # Choice submenu, select English.
            child.expect("Saved: language (project)")
            child.send("q")
            self.assertEqual(child.finish(), 0)
        result = self.run_jls("ai", "como criar uma variavel?")
        self.assertIn("variable", result.stdout.casefold())
        self.assertFalse(self.config.exists())
        document = json.loads(self.settings().project_path.read_text())
        self.assertEqual(document["settings"]["language"], "en-US")

    def test_cpp_save_preserves_ai_values_and_failure_not_success(self):
        self.config.write_text("aiFutureOption=keep\nprivateCredential=DO_NOT_EXPORT\n", encoding="utf-8")
        s = self.settings()
        s.set("read_file", "allow", confirmed=True)
        self.run_jls("config", "theme", "light")
        values = self.settings().values
        self.assertEqual(values["aiFutureOption"], "keep")
        self.assertEqual(self.settings().get("read_file"), "allow")
        # Theme must not materialize every native default and override profile behavior.
        self.assertNotIn("aiEntityMemory", values)
        self.assertNotIn("aiLanguage", values)
        lock = Path(str(self.config) + ".lock")
        lock.write_text("owned by test")
        try:
            result = self.run_jls("config", "theme", "dark", ok=False)
            self.assertIn("Nao foi possivel salvar", result.stderr + result.stdout)
            self.assertEqual(self.settings().get("theme"), "light")
        finally:
            lock.unlink()

    def test_piped_config_readonly_status_and_real_version(self):
        before = self.fixture.snapshot()
        result = self.run_jls("config")
        self.assertIn("read-only", result.stdout)
        self.assertEqual(before, self.fixture.snapshot())
        self.assertIn("3.2.0", self.run_jls("--version").stdout)
        self.assertIn("Observação: desligada", self.run_jls("ai", "status").stdout)

    def test_export_import_reset_with_real_enter_cancel(self):
        self.config.write_text("privateCredential=DO_NOT_EXPORT\n", encoding="utf-8")
        exported = self.fixture.work / "exportação real.json"
        incoming = self.fixture.work / "incoming.json"
        incoming.write_text(json.dumps({"schema": 1, "settings": {"spinner": False}}), encoding="utf-8")
        with self.launch("config") as child:
            child.expect("JLS AI config")
            child.send("\x1b[B" * 4 + "\r")  # Restore submenu, not Close.
            child.expect("Exportar configurações")
            child.send("\x1b[B\r")
            child.expect("Caminho do arquivo")
            child.send(str(exported) + "\r")
            child.expect("Exportado sem segredos/permissões.")
            self.assertNotIn("DO_NOT_EXPORT", exported.read_text(encoding="utf-8"))
            offset = child.send("\x1b[B\r")
            child.expect("Caminho do arquivo", offset=offset)
            child.send(str(incoming) + "\r")
            child.expect("Confirmação")
            self.accept(child)
            child.expect("Importação validada e salva.")
            self.assertFalse(self.settings().get("spinner"))
            offset = child.send("\x1b[A\x1b[A\r")  # Back to first item: Reset.
            child.expect("Confirmação", offset=offset)
            child.send("\r")
            child.expect("Restaurar", offset=0)
            self.assertFalse(self.settings().get("spinner"))
            offset = child.send("\r")
            child.expect("Confirmação", offset=offset)
            self.accept(child)
            child.expect("Configurações restauradas.")
            child.send("q")
            self.assertEqual(child.finish(), 0)
        self.assertTrue(self.settings().get("spinner"))
        self.assertIn("privateCredential=DO_NOT_EXPORT", self.config.read_text())

    def test_ctrl_c_restores_terminal_and_closes_menu(self):
        with self.launch("config") as child:
            child.expect("JLS AI config")
            child.send("\x03")
            self.assertEqual(child.finish(), 0)
        self.assertIn("\x1b[?25h", child.output())

    def test_status_returns_failure_for_bad_settings_not_fake_success(self):
        self.config.write_bytes(b"\xff\xfeinvalid")
        result = self.run_jls("ai", "status", ok=False)
        self.assertIn("verificacao falhou", result.stdout)

    def test_exact_main_menu_restore_submenu_and_close(self):
        self.settings().set("spinner", False)
        with self.launch("config") as child:
            child.expect("JLS AI config")
            for title in ("Idioma", "Cache", "Tema", "Permissões", "Restaurar", "Close"):
                child.expect(title)
            self.assertNotIn("JLScript AI Settings", child.output())
            self.assertNotIn("Workspace:", child.output())
            # Navigation alone changes no setting. Restore needs submenu + Y/N.
            offset = child.send("\x1b[B" * 4 + "\r")
            child.expect("Restaurar configurações", offset=offset)
            self.assertFalse(self.settings().get("spinner"))
            offset = child.send("\r")
            child.expect("Confirmação", offset=offset)
            child.expect("Y", offset=offset)
            child.expect("N", offset=offset)
            child.send("\r")  # Default N: no mutation.
            child.expect("Cancelado. Nada foi alterado.")
            self.assertFalse(self.settings().get("spinner"))
            offset = child.send("\r")
            child.expect("Confirmação", offset=offset)
            self.accept(child)
            child.expect("Configurações restauradas.")
            self.assertTrue(self.settings().get("spinner"))
            offset = child.send("\x1b")
            child.expect("Close", offset=offset)
            child.send("\x1b[F\r")  # Close -> Enter.
            self.assertEqual(child.finish(), 0)

    def test_cache_view_and_real_cleanup_preserve_unrelated_file(self):
        directory = Path(self.fixture.env["JLS_AI_SESSION_DIR"])
        SessionStore("fixture", directory).save(ShortMemory())
        unrelated = directory / "keep.json"
        unrelated.write_text('{"keep":true}', encoding="utf-8")
        with self.launch("config") as child:
            child.expect("JLS AI config")
            child.send("\x1b[B\r\r")  # Cache -> View cache.
            child.expect("Arquivos: 1")
            offset = child.send("\x1b")
            child.expect("Ver cache", offset=offset)
            child.send("\x1b[B\r")  # Clear.
            child.expect("Confirmação")
            self.accept(child)
            child.expect("Cache limpo: 1 arquivos removidos.")
            child.send("q")
            self.assertEqual(child.finish(), 0)
        self.assertEqual(SessionStore("fixture", directory).cache_info()["files"], 0)
        self.assertTrue(unrelated.exists())

    def test_menu_colors_dark_light_and_monochrome(self):
        self.fixture.env.pop("NO_COLOR", None)
        self.fixture.env.pop("JLS_NO_COLOR", None)
        with self.launch("config") as child:
            child.expect("JLS AI config")
            child.expect("Close")
            self.assertRegex(child.output(), r"\x1b\[(?:1;)?(?:3[0-7]|9[0-7])(?:;[0-9]+)*m")
            child.send("\x1b[B\x1b[B\r")  # Theme submenu.
            child.expect("Monocromático")
            child.send("\x1b[B\r")
            child.expect("Salvo: theme")
            self.assertEqual(self.settings().get("theme"), "light")
            offset = child.send("\x1b[B\r")
            child.expect("Salvo: theme", offset=offset)
            self.assertEqual(self.settings().get("theme"), "mono")
            child.send("q")
            self.assertEqual(child.finish(), 0)

    @unittest.skipUnless(os.environ.get("JLS_TEST_INSTALLED") == "1", "Explicit installed-runtime verification only")
    def test_powershell_global_jls_config_without_source_override(self):
        self.assertNotIn("JLS_AI_PATH", self.fixture.env)
        self.fixture.env.pop("NO_COLOR", None)
        self.fixture.env.pop("JLS_NO_COLOR", None)
        shell = str(Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/powershell.exe")
        with PtyProcess([shell, "-NoLogo", "-NoProfile", "-Command", "jls config; exit $LASTEXITCODE"], self.fixture) as child:
            child.expect("JLS AI config")
            child.expect("Idioma")
            child.expect("Close")
            self.assertRegex(child.output(), r"\x1b\[(?:1;)?(?:3[0-7]|9[0-7])(?:;[0-9]+)*m")
            child.send("\x1b[F\r")
            self.assertEqual(child.finish(), 0)


if __name__ == "__main__":
    unittest.main()
