"""Local-only real REPL input through Windows ConPTY; no external dependencies."""
import ctypes
import json
import os
import re
from pathlib import Path
import subprocess
import sys
import unittest
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packages"))
from test_confirmation_windows import PtyProcess
if os.name == "nt":
    from test_confirmation_windows import Coord, kernel
import test_packages as packages


@unittest.skipUnless(os.name == "nt", "Windows ConPTY required")
class ReplEditor(unittest.TestCase):
    def setUp(self):
        self.fixture = packages.Packages(methodName="runTest")
        self.fixture.setUp()
        self.fixture.env["TERM_PROGRAM"] = "vscode"
        self.result = self.fixture.project / "result.txt"
        self.ready = self.fixture.project / "ready.txt"
        self.setup_source = self.fixture.project / "repl-setup.jls"
        self.setup_source.write_text('import #file\nfunc resultado(v) { file.escrever("result.txt", v) }\nfunc captura() { va n = chat("Nome? "); mostrar(n); resultado(n) }\nfile.escrever("ready.txt", "ready")\n', encoding="utf8")

    def expect_file(self, path, value, timeout=8):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if path.exists() and path.read_text(encoding="utf8") == value:
                return
            time.sleep(0.02)
        self.fail(f"Real runtime file {path} did not contain {value!r}")

    def launch(self):
        self.ready.unlink(missing_ok=True)
        p = PtyProcess([str(packages.JLS), "--no-color", "repl"], self.fixture)
        try:
            p.expect("jls>",timeout=25)
            p.send(".load " + self.setup_source.as_posix() + "\r")
            self.expect_file(self.ready, "ready",timeout=25)
        except BaseException:
            # A failed __enter__ never reaches the caller's with/finally. Close
            # this test-owned PTY here and retain its output for diagnosis.
            p.close()
            raise
        return p

    def test_pipe_preserves_context_without_banner_or_ansi(self):
        result = subprocess.run([str(packages.JLS), "--no-color", "repl"],
            input="va x = 10\nx\nx + 5\n.exit\n", text=True, encoding="utf8",
            capture_output=True, cwd=self.fixture.project, env=self.fixture.env, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(result.stdout.strip().splitlines(), ["10", "15"])
        self.assertNotIn("\x1b", result.stdout)

    def test_system_watch_refresh_cancel_and_runtime_survives(self):
        with self.launch() as p:
            offset=p.send('.system memory --watch\r')
            p.expect('Monitoramento ativo',offset)
            time.sleep(1.2)
            offset=p.send('\x03')
            p.expect('jls>',offset)
            p.send('resultado(40+2)\r')
            self.expect_file(self.result,'42')
            p.send('sair\r')
            self.assertEqual(p.finish(),0)

    def test_monitor_updates_rate_and_stops_without_losing_session(self):
        with self.launch() as p:
            offset=p.send('.monitor --interval 200\r')
            p.expect('JLShell Monitor',offset)
            p.expect('Atualizacao 2',offset)
            p.expect('Atualizacoes/s',offset)
            offset=p.send('\x03')
            p.expect('jls>',offset)
            p.send('resultado(43)\r')
            self.expect_file(self.result,'43')
            p.send('sair\r')
            self.assertEqual(p.finish(),0)

    def test_loading_is_visible_and_effects_can_disable_it(self):
        with self.launch() as p:
            offset=p.send('.system cpu\r')
            p.expect('Coletando dados reais...',offset)
            p.expect('CPU:',offset)
            p.send('.config set terminal.effects.enabled false\r')
            time.sleep(.1)
            offset=p.send('.system cpu\r')
            p.expect('CPU:',offset)
            self.assertNotIn('Coletando dados reais...',p.output()[offset:])
            p.send('sair\r')
            self.assertEqual(p.finish(),0)

    def test_clear_and_exit_shortcuts_keep_session_usable(self):
        with self.launch() as p:
            p.send('va retained=42\r\x0cresultado(retained)\r')
            self.expect_file(self.result,"42")
            p.send('clear\rresultado(retained+1)\r')
            self.expect_file(self.result,"43")
            p.send('sair\r')
            self.assertEqual(p.finish(),0)
        with self.launch() as p:
            p.send('\x04')
            self.assertEqual(p.finish(),0)

    def test_clear_erases_real_conpty_viewport_and_preserves_variables(self):
        with self.launch() as p:
            p.send('va retained=42\r')
            for number, command in enumerate(('clear\r','limpar\r','cls\r','\x0c')):
                p.send('para(va i=0;i<60;i++){ mostrar("OLD_LINE_"+i) }\r')
                p.expect('OLD_LINE_59')
                offset=p.send(command+f'resultado(retained+{number})\r')
                self.expect_file(self.result,str(42+number))
                # Windows 10 ConPTY consumes ED 3 instead of forwarding it.
                # The authenticated bridge test below covers frontend scrollback.
                p.expect('\x1b[H',offset)
            p.send('sair\r')
            self.assertEqual(p.finish(),0)

    def test_sair_returns_to_parent_shell_that_remains_usable(self):
        script="console.log(JSON.stringify(require('./vscode-extension-tools/execution/jlshell-manager').shellLaunch(process.argv[1])))"
        launch=json.loads(subprocess.check_output(['node','-e',script,str(packages.JLS)],
            cwd=packages.REPO,text=True,encoding='utf8'))
        with PtyProcess([launch['shellPath'],*launch['shellArgs']],self.fixture) as p:
            p.expect('jls>')
            offset=p.send('sair\r')
            p.expect('PS ',offset)
            p.send("[IO.File]::WriteAllText('parent.txt','PARENT_ALIVE')\r")
            self.expect_file(self.fixture.project/'parent.txt','PARENT_ALIVE')
            p.send('exit\r')
            self.assertEqual(p.finish(),0)

    def test_cursor_home_end_delete_and_unicode(self):
        with self.launch() as p:
            p.expect("jls>")
            p.send('resultado("ola mndo")' + "\x1b[D" * 5 + "u\r")
            self.expect_file(self.result, "ola mundo")
            p.send("10 + 2\x1b[H\x1b[3~3\x1b[F\x7f5\x1b[Hresultado(\x1b[F)\r")
            self.expect_file(self.result, "35")
            p.send('resultado("á🇧🇷X")' + "\x1b[D" * 2 + "\x7f\x7fç\r")
            self.expect_file(self.result, "áç")
            p.send(".exit\r")
            self.assertEqual(p.finish(), 0)

    def test_bracketed_paste_waits_for_separate_enter(self):
        with self.launch() as p:
            p.expect("jls>")
            offset = p.send('\x1b[200~resultado("PASTE_EXECUTED")\nva pasted = 41\nresultado(pasted + 1)\n\x1b[201~')
            p.expect("pasted + 1", offset)
            self.assertFalse(self.result.exists(), "Pasted code executed without user confirmation")
            p.send("\r")
            self.expect_file(self.result, "42")
            p.send(".exit\r")
            self.assertEqual(p.finish(), 0)

    def test_colored_prompt_and_exit(self):
        for name in ("NO_COLOR", "JLS_NO_COLOR"):
            self.fixture.env.pop(name, None)
        with PtyProcess([str(packages.JLS), "repl"], self.fixture) as p:
            p.expect("❯")
            display = re.sub(r"\x1b\[[0-?]*[ -/]*[@-~]", "", p.output())
            self.assertIn("┌─(jls)─❯", display)
            p.send("sair\r")
            self.assertEqual(p.finish(), 0)

    def test_exit_returns_to_parent_shell(self):
        wrapper = self.fixture.project / "parent.cmd"
        wrapper.write_text(
            f'@echo off\n"{packages.JLS}" --no-color repl\n'
            'if errorlevel 1 exit /b 1\n'
            'echo PARENT_READY\n'
            'set /p "reply="\n'
            'if "%reply%"=="alive" (echo PARENT_INPUT_OK) else (exit /b 1)\n',
            encoding="utf8",
        )
        with PtyProcess([os.environ["COMSPEC"], "/d", "/q", "/c", str(wrapper)], self.fixture) as p:
            p.expect("jls>")
            offset = p.send("sair\r")
            p.expect("PARENT_READY", offset)
            offset = p.send("alive\r")
            p.expect("PARENT_INPUT_OK", offset)
            self.assertEqual(p.finish(), 0)

    def test_pasted_commands_require_one_enter_per_command(self):
        (self.fixture.project / "marker.txt").write_text("command with spaces\n", encoding="utf8")
        with PtyProcess([str(packages.JLS), "--no-color", "repl"], self.fixture) as p:
            p.expect("jls>")
            offset = p.send('\x1b[200~detectar .\nestatisticas .\n'
                            'procurar "command with spaces" marker.txt\nsair\n'
                            'file.escrever("unexpected.txt", "executado")\x1b[201~')
            p.expect("estatisticas .", offset)
            confirmed = p.send("\r")
            p.expect("Comandos colados.", confirmed)
            p.expect("jls> detectar .", confirmed)
            self.assertNotIn("Files / Arquivos:", p.output()[confirmed:])
            moved = p.send("\r")
            p.expect("Files / Arquivos:", moved)
            p.expect("jls> estatisticas .", moved)
            moved = p.send("\r")
            p.expect("Files / Arquivos:", moved)
            p.expect('jls> procurar "command with spaces" marker.txt', moved)
            moved = p.send("\r")
            p.expect("marker.txt:1: command with spaces", moved)
            p.expect("jls> sair", moved)
            after_cancel = p.send('\x03')
            p.expect("^C", after_cancel)
            p.send('file.escrever("result.txt", "44")\r')
            self.expect_file(self.result, "44")
            self.assertFalse((self.fixture.project / "unexpected.txt").exists())
            self.assertNotIn("Expected at most one path", p.output()[offset:])
            self.assertNotIn("...>", p.output()[moved:])
            p.send("sair\r")
            self.assertEqual(p.finish(), 0)

    def test_cancel_history_search_and_multiline(self):
        with self.launch() as p:
            p.expect("jls>")
            offset = p.send("va sessionValue = 25\r")
            p.expect("jls>", offset)
            offset = p.send("\x12sessionValue\r\r")
            p.expect("jls>", offset)
            p.send("va abandoned = 1\x03")
            p.expect("^C", offset)
            offset = p.send("func soma(a, b) {\r")
            p.expect("...>", offset)
            p.send("retorne a + b\r}\r")
            p.expect("jls>", offset)
            p.send("resultado(soma(2, 3))\r")
            self.expect_file(self.result, "5")
            p.send(".exit\r")
            self.assertEqual(p.finish(), 0)

    def test_resize_and_output_do_not_stop_input(self):
        with self.launch() as p:
            p.expect("jls>")
            offset = p.send("para (va i=0; i<180; i++) { mostrar(i) }\r")
            p.expect("\r\n179", offset)
            p.expect("jls>", offset)
            p.send("20 + 5")
            kernel.ResizePseudoConsole.argtypes = [ctypes.c_void_p, Coord]
            kernel.ResizePseudoConsole.restype = ctypes.c_long
            self.assertGreaterEqual(kernel.ResizePseudoConsole(p.console, Coord(48, 20)), 0)
            p.send("\x1b[H\x1b[3~3\x1b[Hresultado(\x1b[F)\r")
            self.expect_file(self.result, "35")
            p.send(".exit\r")
            self.assertEqual(p.finish(), 0)

    def test_history_persists_but_drops_secrets(self):
        with self.launch() as p:
            p.expect("jls>")
            offset = p.send("va retainedName = 83\r")
            p.expect("jls>", offset)
            offset = p.send('va authorization = "never-store-this-value"\r')
            p.expect("jls>", offset)
            p.send(".exit\r")
            self.assertEqual(p.finish(), 0)

        history = Path(self.fixture.env["JLS_HISTORY_PATH"]).read_text(encoding="utf8")
        self.assertIn("retainedName", history)
        self.assertNotIn("authorization", history)
        self.assertNotIn("never-store", history)
        with self.launch() as p:
            p.expect("jls>")
            offset = p.send("\x12retainedName\r\r")
            p.expect("retainedName", offset)
            p.send(".exit\r")
            self.assertEqual(p.finish(), 0)

    def test_editor_does_not_steal_program_chat_input(self):
        with self.launch() as p:
            p.send("captura()\rLúcas\r")
            self.expect_file(self.result, "Lúcas")
            p.send(".exit\r")
            self.assertEqual(p.finish(), 0)

    def test_explicit_user_external_command(self):
        with self.launch() as p:
            p.send('! echo USER_COMMAND> external-result.txt\r')
            deadline=time.monotonic()+8
            path=self.fixture.project/"external-result.txt"
            while time.monotonic()<deadline and not path.exists():time.sleep(.02)
            self.assertTrue(path.exists(),p.output())
            self.assertEqual(path.read_text().strip(),"USER_COMMAND")
            p.send('.exit\r')
            self.assertEqual(p.finish(),0)

    def test_ctrl_c_interrupts_running_runtime_and_shell_survives(self):
        with self.launch() as p:
            p.send('file.escrever("interrupt-ready.txt", "READY"); enquanto (true) {}\r')
            self.expect_file(self.fixture.project/"interrupt-ready.txt", "READY")
            offset=p.send('\x03')
            p.expect('interrompida',offset)
            p.send('resultado(42)\r')
            self.expect_file(self.result,'42')
            p.send('.exit\r')
            self.assertEqual(p.finish(),0)

    def test_terminal_config_menu_returns_to_repl(self):
        with self.launch() as p:
            offset=p.send('.config\r')
            p.expect('Configuracoes do terminal',offset)
            p.send('0\r')
            p.send('resultado(123)\r')
            self.expect_file(self.result,'123')
            p.send('.exit\r')
            self.assertEqual(p.finish(),0)

    def test_ctrl_c_interrupts_long_wait_without_waiting_for_deadline(self):
        with self.launch() as p:
            ready = self.fixture.project / "sleep-ready.txt"
            p.send('tempo.depois(50 ms, func() { file.escrever("sleep-ready.txt", "READY") }); esperar(60000)\r')
            self.expect_file(ready, "READY")
            offset = p.send('\x03')
            p.expect('interrompida', offset, timeout=3)
            p.send('resultado(99)\r')
            self.expect_file(self.result, '99')
            p.send('.exit\r')
            self.assertEqual(p.finish(), 0)

    def test_native_database_and_bytes_completion_is_passive(self):
        (self.fixture.project / "input.bin").write_bytes(b'\x00\xffDATA')
        with self.launch() as p:
            offset=p.send('import #database como db\rva banco = db.sqlite(":memory:")\rva dados = file.lerBytes("input.bin")\r')
            p.expect('dados =',offset)
            for prefix,completed in (('banco.buscarU','banco.buscarUm'),('dados.paraH','dados.paraHex')):
                offset=p.send(prefix+'\t')
                p.expect(completed,offset)
                p.send('\x03')
            p.send('resultado("COMPLETION_PASSIVE")\r')
            self.expect_file(self.result,'COMPLETION_PASSIVE')
            p.send('.exit\r')
            self.assertEqual(p.finish(),0)

    def test_package_completion_uses_local_catalog_without_installing(self):
        with self.launch() as p:
            offset=p.send('.install hel\t')
            p.expect('.install hello',offset)
            self.assertFalse((self.fixture.project/'.jls/packages/hello').exists())
            p.send('\x03.exit\r')
            self.assertEqual(p.finish(),0)

    def test_async_thread_output_preserves_partial_input(self):
        with self.launch() as p:
            p.send('import #thread\rva background = thread.criar(func() { esperar(400 ms); import #file; mostrar("ASYNC_THREAD_EVENT"); file.escrever("async-fired.txt", "Y") }); background.iniciar(); file.escrever("thread-ready.txt", "READY")\r')
            self.expect_file(self.fixture.project/'thread-ready.txt','READY')
            p.send('resultado("AFTER_ASYNC")')
            self.expect_file(self.fixture.project/'async-fired.txt','Y')
            p.send('\r')
            self.expect_file(self.result,'AFTER_ASYNC')
            p.send('.exit\r')
            self.assertEqual(p.finish(),0)


if __name__ == "__main__":
    unittest.main()
