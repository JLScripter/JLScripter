"""Actual jls.exe -> persistent Python worker -> controlled HTTP failover (no personal API)."""

import json
import os
import queue
import subprocess
import tempfile
import threading
import time
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
JLS = Path(os.environ.get("JLS_EXECUTABLE", ROOT / "bin/jls.exe"))


class Handler(BaseHTTPRequestHandler):
    requests = []
    started = threading.Event()

    def log_message(self, *args):
        pass

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        type(self).requests.append((self.path, body))
        if self.path == "/api/chat":
            self.send_response(402)
            self.end_headers()
            return
        if "CANCEL_TEST" in body["messages"][-1]["content"]:
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.end_headers()
            self.wfile.write(b'data: {"choices":[{"delta":{"content":"partial"}}]}\n\n')
            self.wfile.flush()
            type(self).started.set()
            time.sleep(2)
            try:
                self.wfile.write(b"data: [DONE]\n\n")
            except OSError:
                pass
            return
        suggestion = json.dumps(
            {"text": 'mostrar("Olá")', "replace_line": True}, ensure_ascii=False
        )
        raw = json.dumps(
            {
                "choices": [{"message": {"content": suggestion}}],
                "usage": {"total_tokens": 5},
            },
            ensure_ascii=False,
        ).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    def do_GET(self):
        raw = b'{"models":[{"name":"catalog-with-no-configured-model"}]}'
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)


@unittest.skipUnless(JLS.is_file(), "Native JLScript executable required")
class NativeWorkerTests(unittest.TestCase):
    def setUp(self):
        from unittest.mock import patch
        clean = {k: v for k, v in os.environ.items()
                 if not k.upper().startswith(("JLS_AI_", "OLLAMA_"))}
        isolation = patch.dict(os.environ, clean, clear=True)
        isolation.start()
        self.addCleanup(isolation.stop)
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        Handler.requests = []
        Handler.started.clear()
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        hook = self.root / "hook"
        hook.mkdir()
        (hook / "sitecustomize.py").write_text("""import sys,os
sys.path.insert(0,os.environ['TEST_SOURCE'])
from urllib.parse import urlsplit
from JLS_AI.providers.http_chat import HTTPChatProvider
original=HTTPChatProvider.__init__
def test_init(self,base_url,*args,**kwargs):
    original(self,base_url,*args,**kwargs)
    self.url=urlsplit(os.environ['TEST_UPSTREAM'])
HTTPChatProvider.__init__=test_init
""")
        package_root = (
            JLS.parent.parent / "tools"
            if os.environ.get("JLS_TEST_INSTALLED") == "1"
            else ROOT
        )
        self.env = {
            **os.environ,
            "PYTHONPATH": str(hook),
            "TEST_SOURCE": str(package_root),
            "TEST_UPSTREAM": f"http://127.0.0.1:{self.server.server_port}",
            "JLS_AI_PATH": str(ROOT / "JLS_AI/main.py"),
            "JLS_CONFIG_PATH": str(self.root / "config.txt"),
            "JLS_AI_ENV_FILE": str(self.root / ".env"),
            "OLLAMA_API_KEY": "test-primary-not-personal",
            "PYTHONDONTWRITEBYTECODE": "1",
            "PYTHONIOENCODING": "utf-8",
        }
        if os.environ.get("JLS_TEST_INSTALLED") == "1":
            self.env.pop("JLS_AI_PATH", None)
        (self.root / ".env").write_text(
            "JLS_AI_PRIMARY_MODEL=primary-model\nJLS_AI_SECONDARY_ENDPOINT=https://backup.example/v1\nJLS_AI_SECONDARY_API_KEY=test-secondary-not-personal\nJLS_AI_SECONDARY_MODEL=backup-chat\nJLS_AI_SECONDARY_CODE_MODEL=backup-code\n"
        )
        self.child = None

    def tearDown(self):
        if self.child:
            self.child.stdin.close()
            self.child.wait(timeout=8)
            self.reader.join(2)
            self.child.stdout.close()
            self.child.stderr.close()
        self.server.shutdown()
        self.server.server_close()
        self.thread.join()
        self.tmp.cleanup()

    def start_worker(self):
        self.child = subprocess.Popen(
            [str(JLS), "--no-color", "ai", "copilot-worker"],
            cwd=ROOT,
            env=self.env,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            encoding="utf-8",
        )
        replies = queue.Queue()

        def read():
            for line in self.child.stdout:
                try:
                    replies.put(json.loads(line))
                except ValueError:
                    pass

        self.reader = threading.Thread(target=read, daemon=True)
        self.reader.start()
        return replies

    def test_two_requests_reuse_native_worker_and_fail_over_on_expired_plan(self):
        replies = self.start_worker()
        pid = self.child.pid
        for identifier, prefix in enumerate(['mostra("Olá")', 'mostr("Olá")'], 1):
            self.child.stdin.write(
                json.dumps(
                    {
                        "id": identifier,
                        "operation": "complete",
                        "prefix": prefix,
                        "approved": True,
                    }
                )
                + "\n"
            )
            self.child.stdin.flush()
            reply = replies.get(timeout=15)
            self.assertEqual(reply["type"], "suggestion", reply)
            self.assertEqual(reply["text"], 'mostrar("Olá")')
            self.assertTrue(reply["replace_line"])
            self.assertEqual(self.child.pid, pid)
            self.assertIsNone(self.child.poll())
        self.assertEqual(
            [r[0] for r in Handler.requests],
            ["/api/chat", "/v1/chat/completions", "/v1/chat/completions"],
        )
        self.assertEqual(Handler.requests[-1][1]["model"], "backup-code")
        prompt = Handler.requests[-1][1]["messages"][-1]["content"]
        document = json.loads(prompt)
        self.assertTrue(document["jlscript_reference"].strip())
        self.assertIn("mostrar", document["jlscript_reference"])
        self.assertEqual(document["prefix"], 'mostr("Olá")')

    def test_cancel_does_not_kill_worker_or_generate_a_replacement_answer(self):
        replies = self.start_worker()
        self.child.stdin.write(
            json.dumps(
                {
                    "id": 1,
                    "operation": "complete",
                    "prefix": "CANCEL_TEST",
                    "approved": True,
                }
            )
            + "\n"
        )
        self.child.stdin.flush()
        self.assertTrue(Handler.started.wait(10))
        self.child.stdin.write('{"id":1,"cancel":true}\n')
        self.child.stdin.flush()
        reply = replies.get(timeout=10)
        self.assertEqual(reply.get("code"), "cancelled", reply)
        self.assertIsNone(self.child.poll())
        self.child.stdin.write(
            json.dumps(
                {
                    "id": 2,
                    "operation": "complete",
                    "prefix": "mostra(1)",
                    "approved": True,
                }
            )
            + "\n"
        )
        self.child.stdin.flush()
        self.assertEqual(replies.get(timeout=10)["type"], "suggestion")

    def test_fast_typing_keeps_newest_request_instead_of_dropping_it(self):
        replies = self.start_worker()
        self.child.stdin.write(
            json.dumps(
                {
                    "id": 1,
                    "operation": "complete",
                    "prefix": "CANCEL_TEST",
                    "approved": True,
                }
            )
            + "\n"
        )
        self.child.stdin.flush()
        self.assertTrue(Handler.started.wait(10))
        packets = [
            {
                "id": identifier,
                "operation": "complete",
                "prefix": "mostra(" + str(identifier) + ")",
                "approved": True,
            }
            for identifier in range(2, 21)
        ]
        self.child.stdin.write("".join(json.dumps(packet) + "\n" for packet in packets))
        self.child.stdin.flush()
        for unused in range(30):
            reply = replies.get(timeout=10)
            if reply.get("id") == 20:
                self.assertEqual(reply["type"], "suggestion", reply)
                self.assertEqual(reply["text"], 'mostrar("Olá")')
                break
        else:
            self.fail("The newest editor request did not receive a response")

    def test_catalog_is_available_before_selecting_model(self):
        (self.root / ".env").write_text("")
        result = subprocess.run(
            [str(JLS), "ai", "models"],
            cwd=ROOT,
            env=self.env,
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=15,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("catalog-with-no-configured-model", result.stdout)


if __name__ == "__main__":
    unittest.main()
