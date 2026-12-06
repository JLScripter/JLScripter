"""Send real Tab/Enter keystrokes to JLShell in Windows ConPTY."""
import os
from pathlib import Path
import sys
import unittest
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packages"))
from test_confirmation_windows import PtyProcess
import test_packages as packages


@unittest.skipUnless(os.name == "nt", "Windows ConPTY required")
class Completion(unittest.TestCase):
    def setUp(self):
        self.fixture = packages.Packages()
        self.fixture.setUp()

    def test_passive_system_suggestion_accepts_enter_without_executing(self):
        with PtyProcess([str(packages.JLS), "--no-color", "repl"], self.fixture) as p:
            p.expect('jls>')
            offset=p.send('.system mem')
            p.expect('memory  [Sistema]',offset)
            offset=p.send('\r')
            time.sleep(.2)
            self.assertNotIn('Total (GiB)',p.output()[offset:])
            offset=p.send('\r')
            p.expect('Total (GiB)',offset)
            p.send('sair\r')
            self.assertEqual(p.finish(),0)

    def test_preview_commands_remain_live_in_same_shell(self):
        script=self.fixture.project/'preview.jls'
        def write(label):
            script.write_text('import #ui\nva app=ui.window()\napp.ui({text("'+label+'")})\nmostrar("'+label+'")\napp.open()\nmostrar("PREVIEW_CLOSED")',encoding='utf8')
        write('PREVIEW_A')
        with PtyProcess([str(packages.JLS), "--no-color", "repl"], self.fixture) as p:
            p.expect('jls>')
            offset=p.send('.run "preview.jls"\r')
            p.expect('PREVIEW_A',offset)
            p.expect('preview>',offset)
            offset=p.send('.preview status\r')
            p.expect('Preview: aberto',offset)
            write('PREVIEW_B')
            offset=p.send('.preview reload\r')
            p.expect('PREVIEW_B',offset)
            p.expect('preview>',offset)
            offset=p.send('.preview reset\r')
            p.expect('Preview restaurado.',offset)
            offset=p.send('.preview close\r')
            p.expect('PREVIEW_CLOSED',offset)
            p.expect('jls>',offset)
            offset=p.send('.preview status\r')
            p.expect('Preview: fechado',offset)
            p.send('.exit\r')
            self.assertEqual(p.finish(),0)

    def test_tab_inside_expression_and_existing_variable(self):
        with PtyProcess([str(packages.JLS), "--no-color", "repl"], self.fixture) as p:
            p.expect("jls>")
            p.send('va uniqueReadinessName = 42\r')
            p.expect("jls>")
            offset = p.send('mos\t(uniqueRead\t)\r')
            p.expect("mostrar(uniqueReadinessName)", offset)
            p.expect("42", offset)
            p.send('.exit\r')
            self.assertEqual(p.finish(), 0)

    def test_tab_members_imports_and_strings(self):
        with PtyProcess([str(packages.JLS), "--no-color", "repl"], self.fixture) as p:
            p.expect("jls>")
            offset = p.send('import #math como calc\r')
            p.expect("jls>", offset)
            offset = p.send('mostrar(calc.rai\t(81))\r')
            p.expect("calc.raiz(81)", offset)
            p.expect("9", offset)
            offset = p.send('mostrar("mos\t")\r')
            p.expect('mostrar("mos")', offset)
            p.send('.exit\r')
            self.assertEqual(p.finish(), 0)

    def test_string_members_use_the_same_registry(self):
        with PtyProcess([str(packages.JLS), "--no-color", "repl"], self.fixture) as p:
            p.expect("jls>")
            offset = p.send('va name = " lucas "\r')
            p.expect("jls>", offset)
            offset = p.send('mostrar(name.apa\t())\r')
            p.expect('name.aparar()', offset)
            p.expect('lucas', offset)
            offset = p.send('mostrar(name.maiusc\t())\r')
            p.expect('name.maiusculo()', offset)
            p.expect('LUCAS', offset)
            offset = p.send('mostrar(name.trimS\t())\r')
            p.expect('name.trimStart()', offset)
            p.expect('lucas', offset)
            p.send('.exit\r')
            self.assertEqual(p.finish(), 0)

    def test_core_file_names_and_fs_import_are_available_without_io(self):
        with PtyProcess([str(packages.JLS), "--no-color", "repl"], self.fixture) as p:
            p.expect("jls>")
            offset=p.send('arquivo.lerLin\t')
            p.expect('arquivo.lerLinhas',offset)
            p.send('\x03')
            offset=p.send('file.readTex\t')
            p.expect('file.readText',offset)
            p.send('\x03')
            offset=p.send('import #f\t')
            p.expect('Sugestoes (2)', offset)
            p.expect('#fl  [Codigo]', offset)
            p.expect('#fs  [Codigo]', offset)
            selected = p.send('\x1b[B\r')
            p.expect('import #fs', selected)
            p.send('\r')
            checked = p.send('mostrar(fs.existe("nao-existe.bin"))\r')
            p.expect('false', checked)
            p.send('.exit\r')
            self.assertEqual(p.finish(),0)

    def test_native_collection_members_use_the_shared_registry(self):
        with PtyProcess([str(packages.JLS), "--no-color", "repl"], self.fixture) as p:
            p.expect("jls>")
            offset = p.send('va numbers = [1]\r')
            p.expect("jls>", offset)
            offset = p.send('numbers.adicionarIn\t(0)\r')
            p.expect('numbers.adicionarInicio(0)', offset)
            p.expect("jls>", offset)
            offset = p.send('mostrar(numbers.taman\t())\r')
            p.expect('numbers.tamanho()', offset)
            p.expect('2', offset)
            offset = p.send('va user = {nome:"Lucas"}\r')
            p.expect("jls>", offset)
            offset = p.send('mostrar(user.getPa\t("nome"))\r')
            p.expect('user.getPath("nome")', offset)
            p.expect('Lucas', offset)
            offset = p.send('mostrar(user.temTodo\t(["nome"]))\r')
            p.expect('user.temTodos(["nome"])', offset)
            p.expect('true', offset)
            p.send('.exit\r')
            self.assertEqual(p.finish(), 0)

    def test_whatsapp_completion_matches_the_import_and_native_client(self):
        self.fixture.env['JLS_WHATSAPP_TOKEN'] = 'controlled-completion-test-token'
        with PtyProcess([str(packages.JLS), '--no-color', 'repl'], self.fixture) as p:
            p.expect('jls>')
            offset = p.send('import #whatsapp como zaplib\r')
            p.expect('jls>', offset)
            offset = p.send('zaplib.abrirCon\t')
            p.expect('zaplib.abrirConversa', offset)
            p.send('\x03')
            offset = p.send('va zap=zaplib.cliente({})\r')
            p.expect('jls>', offset)
            offset = p.send('zap.enviarLoc\t')
            p.expect('zap.enviarLocalizacao', offset)
            p.send('\x03.exit\r')
            self.assertEqual(p.finish(), 0)


if __name__ == "__main__":
    unittest.main()
