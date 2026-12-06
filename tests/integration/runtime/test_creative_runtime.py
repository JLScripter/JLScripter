"""Exercise the native audio and inference endpoints through the shipped CLI."""
import array
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile
import threading
import unittest
import wave
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

EXE = str(Path(os.environ["JLS_TEST_EXE"]).resolve())


class CreativeRuntime(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def run_jls(self, script, *, env=None, error=None):
        (self.root / "main.jls").write_text(script, encoding="utf-8")
        result = subprocess.run([EXE, "run", "main.jls"], cwd=self.root,
                                capture_output=True, encoding="utf-8", errors="replace",
                                env={**os.environ, "JLS_NO_UPDATE_CHECK": "1", **(env or {})}, timeout=70)
        output = result.stdout + result.stderr
        if error:
            self.assertNotEqual(result.returncode, 0, output)
            self.assertIn(error, output)
        else:
            self.assertEqual(result.returncode, 0, output)
        return output.strip()

    def pcm(self, name, channels, rate):
        with wave.open(str(self.root / name), "rb") as wav:
            self.assertEqual((wav.getnchannels(), wav.getframerate(), wav.getsampwidth()),
                             (channels, rate, 2))
            return array.array("h", wav.readframes(wav.getnframes()))

    def test_gain_and_normalize(self):
        self.run_jls('''import [#audio, #fl];
va som = audio.sine(250, 0.1, 8000);
som.exportar("original.wav");
va ajustado = som
    >> normalizar(-6)
    >> limiter(-12);
ajustado.exportar("limited.wav");''')
        original = self.pcm("original.wav", 1, 8000)
        limited = self.pcm("limited.wav", 1, 8000)
        self.assertEqual(len(original), 800)
        self.assertEqual(len(limited), 800)
        self.assertAlmostEqual(max(original), 16384, delta=2)
        self.assertAlmostEqual(max(limited), 32768 * 10 ** (-12/20), delta=2)

    def test_schedule_and_independent_notes(self):
        self.run_jls('''import [#fl, #audio];
va s = audio.square(100, 0.04, 8000);
s.raiz("C3");
va projeto = fl.criar();
projeto.bpm(120);
va p = projeto.pattern({passos:4});
va esquerda = p.nota(s, 0, "C3");
esquerda.pan(-1);
esquerda.volume(0.5);
va direita = p.nota(s, 2, "C3");
direita.pan(1);
projeto.renderizar().exportar("mix.wav");''')
        pcm = self.pcm("mix.wav", 2, 44100)
        self.assertEqual(len(pcm), 2 * 22050)
        left, right = pcm[0::2], pcm[1::2]
        self.assertAlmostEqual(max(left[:1000]), 8192, delta=2)
        self.assertEqual(max(map(abs, right[:1000])), 0)
        self.assertEqual(max(map(abs, left[11025:])), 0)
        self.assertAlmostEqual(max(right[11025:12025]), 16384, delta=2)
        self.assertFalse(any(pcm[4000:21000]))

    def test_validation(self):
        self.run_jls('import #fl; fl.pattern().render();', error="JLS-AUDIO-001")
        self.run_jls('import #audio; va s = audio.sine(440,0.1) >> normalizar();',error="JLS-AUDIO-002")
        self.run_jls('import [#audio,#fl]; fl.pattern().notes(audio.sine(440,0.1),"Q9");',error="Music")
        self.run_jls('import [#audio,#fl]; fl.pattern({steps:2}).notes(audio.sine(440,0.1),"A2*3");',error="MusicSequenceError")

    def test_provider_protocols(self):
        requests = []

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *args):
                pass

            def do_POST(self):
                body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                requests.append((self.path, body, self.headers.get("Authorization")))
                message = {"role": "assistant", "content": body["messages"][-1]["content"] + "!"}
                reply = {"message": message} if self.path == "/api/chat" else {"choices": [{"message": message}]}
                data = json.dumps(reply).encode()
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

        with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                url = "http://127.0.0.1:" + str(server.server_port)
                for factory, endpoint, name in [("api", "/v1/chat/completions", "API"), ("ollama","/api/chat","OLLAMA")]:
                    output = self.run_jls(f'''import #ia;
va bot = ia.criar({{modelo:ia.{factory}("test-model")}});
bot.sistema("instrucoes");
mostrar(bot >> perguntar("um"));
mostrar(bot.ask("dois"));
mostrar(bot.regenerar());''', env={"JLS_IA_"+name+"_URL":url,"JLS_IA_"+name+"_KEY":"test-token"})
                    self.assertIn("dois!", output)
                    three = requests[-3:]
                    self.assertTrue(all(path == endpoint for path, _, _ in three))
                    self.assertEqual(three[0][2], "Bearer test-token")
                    self.assertEqual([len(body["messages"]) for _, body, _ in three], [2,4,4])
                    self.assertEqual(three[-1][1]["messages"][2]["content"], "um!")
            finally:
                server.shutdown()
                thread.join()

    @unittest.skipUnless(os.environ.get("JLS_TEST_GGUF") and os.environ.get("JLS_AI_LLAMA_SERVER"),
                         "configure um modelo GGUF e llama-server para o teste de inferencia")
    def test_real_gguf(self):
        model = json.dumps(Path(os.environ["JLS_TEST_GGUF"]).resolve().as_posix(), ensure_ascii=False)
        result = self.run_jls(f'''import #ia;
va bot = ia.criar({{modelo:ia.gguf({model}),contexto:512,threads:2,maxTokens:16,temperatura:0}});
mostrar(bot.detokenizar(bot.tokenizar("JLScript")));
mostrar(bot.perguntar("What is 2 + 2? Reply with the number only."));
bot.descarregar();''')
        self.assertIn("JLScript", result)
        self.assertIn("4", result)


if __name__ == "__main__":
    unittest.main(verbosity=2)
