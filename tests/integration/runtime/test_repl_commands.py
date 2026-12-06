"""Actual persistent runtime and CLI handlers, isolated from user settings/history."""
import os
import json
from pathlib import Path
import subprocess
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packages"))
import test_packages as packages


class ReplCommands(unittest.TestCase):
    def setUp(self):
        self.fixture = packages.Packages(methodName="runTest")
        self.fixture.setUp()

    def repl(self, source):
        p = subprocess.run([str(packages.JLS), "--no-color", "repl"], input=source,
            text=True, encoding="utf8", capture_output=True, cwd=self.fixture.project,
            env=self.fixture.env, timeout=25)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertNotIn("\x1b", p.stdout + p.stderr)
        return p.stdout + p.stderr

    def test_reset_and_passive_bindings(self):
        output = self.repl('va privateValue = "VALUE_NOT_TO_SHOW"\n.vars\n.reset\n.vars\nprivateValue\n.exit\n')
        self.assertIn("privateValue : string", output)
        self.assertNotIn("VALUE_NOT_TO_SHOW", output)
        self.assertIn("JL", output)

    def test_real_load_run_reload_paths_and_cwd(self):
        target = self.fixture.project / "pasta com espaço"
        target.mkdir()
        script = target / "ação.jls"
        script.write_text('mostrar("REAL_FILE_EXECUTED")\n', encoding="utf8")
        output = self.repl(f'.cd "{target.as_posix()}"\n.cwd\n.load "{script.name}"\n.reload\n.run "{script.name}"\n.exit\n')
        self.assertIn("pasta com espaço", output)
        self.assertEqual(output.count("REAL_FILE_EXECUTED"), 3, output)

    def test_editor_and_break_preserve_context(self):
        output = self.repl('.editor\nfunc soma(a,b) {\nretorne a+b\n}\n')
        self.assertIn("Ctrl+D", output)
        output = self.repl('func abandonado() {\n.break\nfunc soma(a,b) {\nretorne a+b\n}\nsoma(2,3)\n.exit\n')
        self.assertIn("5", output.splitlines())

    def test_help_suggestion_and_time_are_not_source(self):
        output = self.repl('.help\n.buid\n.time mostrar("STRING_KEPT")\n.exit\n')
        for name in (".run", ".build", ".editor", ".vars", ".registry", ".config"):
            self.assertIn(name, output)
        self.assertIn("Voce quis dizer '.build'", output)
        self.assertIn("STRING_KEPT", output)
        self.assertIn(" ms", output)
        self.assertNotIn("JL003", output)

    def test_focused_registry_help_and_categories(self):
        output = self.repl('.help build\n.exit\n')
        self.assertIn('.build [arquivo.jls]', output)
        self.assertIn('Categoria: Build', output)
        self.assertIn('--release', output)
        self.assertNotIn('.registry', output)
        output = self.repl('.help Build\n.exit\n')
        for name in ('.build', '.compile', '.targets'):
            self.assertIn(name, output)
        self.assertNotIn('.history', output)

    def test_unfinished_source_quotes_reach_official_parser(self):
        output=self.repl('mostrar("incompleta\ncontinua")\n.exit\n')
        self.assertNotIn("aspas nao finalizadas no comando",output)

    def test_session_ast_limit_does_not_remove_existing_bindings(self):
        program=self.fixture.project/"too-large.jls"
        program.write_text('va repeated=0\n'*220000,encoding="utf8")
        output=self.repl('va retained=17\n.load "too-large.jls"\nretained\n.exit\n')
        self.assertIn("Limite de AST",output)
        self.assertIn("17",output.splitlines())

    def test_terminal_settings_saved_and_validated(self):
        for args, status in ((["set","terminal.promptStyle","context"],0),
                             (["set","terminal.historyLimit","200"],0),
                             (["set","terminal.historyLimit","-1"],2)):
            result = subprocess.run([str(packages.JLS), "--no-color", "config", *args],
                env=self.fixture.env, cwd=self.fixture.project, text=True, encoding="utf8", capture_output=True, timeout=10)
            self.assertEqual(result.returncode,status,result.stdout+result.stderr)
        output=self.repl('.config get terminal.promptStyle\n.config get terminal.historyLimit\n.exit\n')
        self.assertIn("context", output.splitlines())
        self.assertIn("200", output.splitlines())

    def test_system_local_read_and_no_external_execution_from_pipe(self):
        text = self.fixture.project / "texto.txt"
        text.write_text("TEXTO_REAL\n\x1b]0;INJECTED_TITLE\a", encoding="utf8")
        output=self.repl('.system cpu\n.system memory\n.system disk\n.system ls\n.cat "texto.txt"\n! echo SHOULD_NOT_RUN > denied.txt\n.exit\n')
        for value in ("CPU:", "RAM:", "Disco:", "texto.txt", "TEXTO_REAL"):
            self.assertIn(value,output)
        self.assertNotIn("INJECTED_TITLE",output)
        self.assertFalse((self.fixture.project/"denied.txt").exists())

    def test_clear_and_sair_without_dot(self):
        output=self.repl('.help clear\n.clear\nclear\nmostrar("AFTER_CLEAR")\nsair\nmostrar("MUST_NOT_RUN")\n')
        self.assertIn("atalho Ctrl+L",output)
        self.assertIn("Comando '.clear' nao encontrado",output)
        self.assertIn("AFTER_CLEAR",output)
        self.assertNotIn("MUST_NOT_RUN",output)

    @unittest.skipUnless(os.name == "nt", "Native Windows metrics")
    def test_native_metrics_json_filters_and_full(self):
        output=self.repl('.system info --json\n.system cpu --json\n.system memory --json\n.system disk --json\n.system processes --filter jls --sort cpu --json\n.system info --full --json\n.exit\n')
        reports=[json.loads(line) for line in output.splitlines() if line.startswith('{')]
        self.assertEqual(len(reports),6,output)
        self.assertIn('Sistema',reports[0]); self.assertIn('Projeto',reports[0])
        self.assertGreater(int(reports[1]['CPU']['Threads']),0)
        self.assertTrue(0<=float(reports[1]['CPU']['Uso (%)'])<=100)
        ram=reports[2]['RAM']; self.assertGreater(float(ram['Total (GiB)']),0)
        self.assertLessEqual(float(ram['Disponivel (GiB)']),float(ram['Total (GiB)']))
        self.assertTrue(any(name.startswith('Disco:') for name in reports[3]))
        rows=next(iter(reports[4].values()))
        self.assertTrue(rows);self.assertTrue(all('jls' in name.lower() for name in rows))
        self.assertTrue(any(name.startswith('Processos') for name in reports[5]))

    def test_missing_dot_suggests_without_execution_and_watch_requires_tty(self):
        output=self.repl('system info\n.system memory --watch\n.system cpu --wrong\n.status\n.context\n.exit\n')
        self.assertIn("'.system info'",output)
        self.assertNotIn('Modelo:',output)
        self.assertIn('terminal interativo',output)
        self.assertIn('Opcao invalida',output)
        self.assertIn('JLShell: READY',output)
        self.assertIn('Modo: REPL',output)

    def test_effects_configuration_and_history_clear(self):
        output=self.repl('.config set terminal.effects.enabled false\n.config set terminal.effects.spinner false\n.config set terminal.effects.typing false\n.config set terminal.effects.speed fast\n.config get terminal.effects.speed\nva HISTORY_SENTINEL=10\n.history clear\n.history\n.exit\n')
        self.assertIn('fast',output.splitlines())
        self.assertIn('Historico limpo.',output)
        self.assertNotIn('HISTORY_SENTINEL',output)

    @unittest.skipUnless(os.name == "nt", "Native Windows metrics")
    def test_monitor_traffic_uptime_and_interval_validation(self):
        output=self.repl('.monitor --json\n.traffic --json\n.uptime --json\n.monitor --interval 0\n.monitor --interval 10001\n.monitor --interval wrong\n.exit\n')
        reports=[json.loads(line) for line in output.splitlines() if line.startswith('{')]
        self.assertEqual(len(reports),3,output)
        self.assertIn('JLShell Monitor',reports[0])
        self.assertIn('CPU',reports[0]);self.assertIn('RAM',reports[0])
        traffic=reports[1]['Rede (trafego agregado das interfaces)']
        self.assertGreaterEqual(traffic['Recebendo (KiB/s)'],0)
        self.assertGreaterEqual(traffic['Enviando (KiB/s)'],0)
        self.assertIn('Tempo de atividade',reports[2])
        self.assertEqual(output.count('--interval exige 100..10000 ms.'),3,output)


if __name__ == "__main__":
    unittest.main()
