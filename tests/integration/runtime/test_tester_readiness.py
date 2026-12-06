"""Real files, HTTP sockets and offline runtime updates.

Artifacts remain under artifacts/readiness for inspection; no credentials or
external messages. Set JLS_EXECUTABLE to exercise an installed runtime too.
"""
import json
import os
from pathlib import Path
import socket
import subprocess
import time
import unittest
import urllib.request
import uuid

REPO = Path(__file__).resolve().parents[3]
JLS = Path(os.environ.get("JLS_EXECUTABLE", str(REPO / "build/jls.exe"))).resolve()


class Readiness(unittest.TestCase):
    def setUp(self):
        self.work = REPO / "artifacts/readiness" / uuid.uuid4().hex
        self.work.mkdir(parents=True)
        self.env = os.environ | {"JLS_NO_UPDATE_CHECK": "1",
            "JLS_CONFIG_PATH": str(self.work / "config.txt"),
            "JLS_UPDATE_CACHE_PATH": str(self.work / "update-cache.json")}

    def run_jls(self, code, ok=True):
        path = self.work / "app.jls"
        path.write_text(code, encoding="utf8")
        p = subprocess.run([str(JLS), "--no-color", "run", str(path)], cwd=self.work,
            capture_output=True, text=True, encoding="utf8", env=self.env, timeout=15)
        (self.work / "last-output.txt").write_text(p.stdout + p.stderr, encoding="utf8")
        self.assertEqual(p.returncode == 0, ok, p.stdout + p.stderr)
        return p.stdout + p.stderr






    def test_file_real_text_binary_directories_and_unicode(self):
        import shutil
        shutil.copy(REPO / "tests/assets/jlscript-vscode-real.png", self.work / "imagem ação.png")
        output = self.run_jls('''import #file como arquivo
arquivo.pasta.criar("pasta ação")
arquivo.escrever("pasta ação/texto coração.txt", "Olá, mundo! 🌎")
arquivo.adicionar("pasta ação/texto coração.txt", " - fim")
mostrar(arquivo.ler("pasta ação/texto coração.txt"))
mostrar(arquivo.info("pasta ação/texto coração.txt").nome)
arquivo.copiar("pasta ação/texto coração.txt", "pasta ação/cópia.txt")
arquivo.mover("pasta ação/cópia.txt", "pasta ação/movido.txt")
mostrar(arquivo.pasta.listar("pasta ação"))
mostrar(arquivo.existe("pasta ação/movido.txt"))
va bytes = arquivo.lerBytes("imagem ação.png")
arquivo.writeBytes("pasta ação/cópia imagem.png", bytes)
arquivo.folder.copy("pasta ação", "pasta cópia")
arquivo.folder.move("pasta cópia", "pasta final")
mostrar(arquivo.info("pasta final/cópia imagem.png").existe)
mostrar("FILE_REAL_OK")
''')
        self.assertIn("FILE_REAL_OK", output)
        self.assertIn("texto coração.txt", output)
        expected = "Olá, mundo! 🌎 - fim".encode("utf8")
        self.assertEqual((self.work / "pasta final/movido.txt").read_bytes(), expected)
        self.assertEqual((self.work / "pasta ação/texto coração.txt").read_bytes(), expected)
        self.assertEqual((self.work / "pasta final/cópia imagem.png").read_bytes(), (self.work / "imagem ação.png").read_bytes())

    def test_file_missing_is_expected_and_never_creates_file(self):
        output = self.run_jls('import #file\nfile.ler("tests/build/phase1-modules/nao-existe.txt")', ok=False)
        self.assertIn("JL005", output)
        self.assertIn("ler/read nao cria arquivos", output)
        self.assertFalse((self.work / "tests/build/phase1-modules/nao-existe.txt").exists())
        self.run_jls('import #file; file.write("tests/build/phase1-modules/existe.txt", "Conteúdo real"); show(file.read("tests/build/phase1-modules/existe.txt"))')
        self.assertEqual((self.work / "tests/build/phase1-modules/existe.txt").read_text(encoding="utf8"), "Conteúdo real")
        self.run_jls('import #file; file.readBytes("")', ok=False)
        self.run_jls('import #file; file.read(".")', ok=False)

    def test_http_listen_port_callback_lifetime_and_stop(self):
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
        script = self.work / "server.jls"
        script.write_text(f'''import #api
let app = api.createServer()
app.get("/", func(req, res) {{ res.send("REAL_HTTP_OK") }})
app.get("/stop", func(req, res) {{ res.send("STOPPED"); app.stop() }})
app.listen({port}, func() {{ show("LISTEN_CALLBACK_OK") }})
show(app.url())
''', encoding="utf8")
        with (self.work / "http-output.txt").open("w", encoding="utf8") as log:
            p = subprocess.Popen([str(JLS), "--no-color", "run", str(script)], cwd=self.work,
                stdout=log, stderr=log, env=self.env)
            try:
                url = f"http://127.0.0.1:{port}"
                deadline = time.monotonic() + 10
                while True:
                    try:
                        with urllib.request.urlopen(url, timeout=0.5) as response:
                            self.assertEqual(response.read(), b"REAL_HTTP_OK")
                        break
                    except OSError:
                        if p.poll() is not None or time.monotonic() > deadline:
                            self.fail((self.work / "http-output.txt").read_text(encoding="utf8"))
                        time.sleep(0.05)
                time.sleep(0.2)
                self.assertIsNone(p.poll(), "Server exited after script instead of retaining its event loop")
                with urllib.request.urlopen(url + "/stop", timeout=3) as response:
                    self.assertEqual(response.read(), b"STOPPED")
                self.assertEqual(p.wait(timeout=5), 0)
            finally:
                if p.poll() is None:
                    p.terminate()
                    p.wait(timeout=5)
        text = (self.work / "http-output.txt").read_text(encoding="utf8")
        self.assertIn("LISTEN_CALLBACK_OK", text)
        self.assertIn(url, text)
        with socket.socket() as s:
            self.assertNotEqual(s.connect_ex(("127.0.0.1", port)), 0)
        self.run_jls('import #api; let a = api.createServer(); a.listen("3000")', ok=False)

    def test_bare_update_is_runtime_and_rejects_invalid_manifest(self):
        path = self.work / "manifest.json"
        env = self.env | {"JLS_UPDATE_MANIFEST": str(path)}
        version = json.loads((REPO / "installer/version.json").read_text())['version']
        for remote, build, code, expected in [(version, 0, 0, "mais recente"), ("999.0.0", 1, 0, "999.0.0"),
                (version, 65000, 0, "65000")]:
            path.write_text(json.dumps({"version": remote, "build": build, "assets": [{"platform": "windows-x64",
                "url": "https://example.invalid/JLS.exe", "installer": "JLS.exe", "sha256": "a"*64, "size": 1}]}))
            args = [str(JLS), "--no-color", "update"] + (["check"] if remote != version or build else [])
            p = subprocess.run(args, env=env, cwd=self.work, capture_output=True, text=True, encoding="utf8", timeout=10)
            self.assertEqual(p.returncode, code, p.stdout + p.stderr)
            self.assertIn(expected, p.stdout + p.stderr)
        path.write_text('{"version": "999.0.0"}')
        p = subprocess.run([str(JLS), "update", "check"], env=env, cwd=self.work,
            capture_output=True, text=True, encoding="utf8", timeout=10)
        self.assertNotEqual(p.returncode, 0)
        self.assertNotIn("mais recente", p.stdout + p.stderr)


if __name__ == "__main__":
    unittest.main()
