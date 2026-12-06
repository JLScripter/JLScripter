"""Repeated saved-file execution in one live JLShell, with no terminal restart."""
import os
from pathlib import Path
import queue
import subprocess
import tempfile
import threading
import unittest

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get("JLS_TEST_EXE", ROOT / "build/jls.exe"))


class RunIsolation(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix="jls-run-")
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.file = self.root / "program.jls"
        self.process = subprocess.Popen([str(EXE), "--no-color", "repl"], cwd=self.root,
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, encoding="utf8", bufsize=1,
            env=os.environ | {"JLS_NO_UPDATE_CHECK": "1", "JLS_HOME": str(self.root / "home")})
        self.lines = queue.Queue()
        self.reader = threading.Thread(target=lambda: [self.lines.put(line.rstrip()) for line in self.process.stdout], daemon=True)
        self.reader.start()
        self.addCleanup(self.stop)

    def stop(self):
        if self.process.poll() is None:
            self.process.stdin.write("sair\n")
            self.process.stdin.flush()
            self.process.wait(timeout=10)
        self.reader.join(timeout=2)
        self.process.stdin.close()
        self.process.stdout.close()

    def send(self, command):
        self.process.stdin.write(command + '\nmostrar("__SYNC__")\n')
        self.process.stdin.flush()
        lines = []
        while True:
            line = self.lines.get(timeout=15)
            if line == "__SYNC__":
                return "\n".join(lines)
            lines.append(line)

    def test_edit_a_to_b_and_reload(self):
        self.file.write_text('mostrar("A")', encoding="utf8")
        self.assertEqual(self.send('.run "program.jls"'), "A")
        self.file.write_text('mostrar("B")', encoding="utf8")
        self.assertEqual(self.send('.reload'), "B")
        self.file.write_text('mostrar("C")', encoding="utf8")
        self.assertEqual(self.send('jls run "program.jls"'), "C")

    def test_prior_program_variables_do_not_leak(self):
        self.file.write_text('va old=42\nmostrar(old)', encoding="utf8")
        self.assertEqual(self.send('.run "program.jls"'), "42")
        self.file.write_text('mostrar(old)', encoding="utf8")
        self.assertIn("JL001", self.send('.run "program.jls"'))
        self.assertIn("JL001", self.send('mostrar(old)'))

    def test_repl_is_preserved_but_not_visible_to_files(self):
        self.send('va retained=17')
        self.file.write_text('mostrar(retained)', encoding="utf8")
        self.assertIn("JL001", self.send('.run "program.jls"'))
        self.assertEqual(self.send('mostrar(retained)'), "17")

    def test_load_imports_declarations_into_the_live_repl(self):
        self.file.write_text('va loaded=42', encoding="utf8")
        self.assertEqual(self.send('.load "program.jls"'), "")
        self.assertEqual(self.send('mostrar(loaded)'), "42")

    def test_modules_are_isolated_and_reimportable(self):
        self.file.write_text('import #calc como math\nmostrar(math.raiz(81))', encoding="utf8")
        for _ in range(3):
            self.assertEqual(self.send('.run "program.jls"'), "9")
        self.assertIn("JL001", self.send('mostrar(math)'))

    def test_failure_then_corrected_file(self):
        self.file.write_text('va n =', encoding="utf8")
        self.assertIn("JL003", self.send('.run "program.jls"'))
        self.file.write_text('ins n=42\nmostrar(n)', encoding="utf8")
        self.assertEqual(self.send('.reload'), "42")


if __name__ == "__main__":
    unittest.main(verbosity=2)
