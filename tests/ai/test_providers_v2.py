"""Real loopback HTTP + subprocess protocols; no personal keys or cloud credits."""

from __future__ import annotations

import base64
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from dataclasses import replace
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from unittest.mock import patch

from JLS_AI.core.assistant import Assistant
from JLS_AI.core.conversations import Conversations
from JLS_AI.core.credentials import CredentialStore
from JLS_AI.core.settings import SettingsManager
from JLS_AI.core.provider_settings import ProviderConfig, ProviderSettings
from JLS_AI.integration.stream_markdown import StreamMarkdown
from JLS_AI.providers import Generation, HTTPChatProvider, ProviderError

ROOT = Path(__file__).resolve().parents[2]


class Handler(BaseHTTPRequestHandler):
    calls = []
    release_json_stream = threading.Event()

    def log_message(self, *args):
        pass

    def do_GET(self):
        self.send_response(200)
        self.end_headers()
        self.wfile.write(json.dumps({"models": [{"name": "real-test-model"}]}).encode())

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        model = body["model"]
        self.calls.append((self.path, body, self.headers.get("Authorization")))
        if model.isdigit():
            self.send_response(int(model))
            self.end_headers()
            return
        if model == "retry" and sum(c[1]["model"] == "retry" for c in self.calls) == 1:
            self.send_response(429)
            self.send_header("Retry-After", "0")
            self.end_headers()
            return
        if model == "fallback" and self.path == "/api/chat":
            self.send_response(405)
            self.end_headers()
            return
        if model == "timeout":
            time.sleep(0.25)
        if model in {"json-full","json-pretty"}:
            raw=json.dumps({"choices":[{"message":{"content":"resposta completa"}}],"usage":None},indent=2 if model=="json-pretty" else None).encode()
            self.send_response(200);self.send_header("Content-Type","application/json");self.send_header("Content-Length",str(len(raw)));self.end_headers();self.wfile.write(raw);return
        self.send_response(200)
        self.send_header(
            "Content-Type",
            (
                "text/event-stream"
                if self.path.startswith("/v1")
                else "application/json" if model=="json-ndjson" else "application/x-ndjson"
            ),
        )
        self.end_headers()
        try:
            if self.path.startswith("/v1"):
                self.wfile.write(
                    b'data: {"choices":[{"delta":{"content":"SSE resposta"},"finish_reason":null}]}\n\n'
                )
                self.wfile.write(
                    b'data: {"choices":[{"delta":{},"finish_reason":"stop"}]}\n\ndata: [DONE]\n\n'
                )
            else:
                if model != "empty":
                    self.wfile.write(
                        json.dumps(
                            {"message": {"content": "Olá, **JLScript**!"},"done":False}
                        ).encode()
                        + b"\n"
                    )
                    self.wfile.flush()
                if model=="json-ndjson":self.release_json_stream.wait(5)
                if model == "cancel":
                    time.sleep(2)
                if model == "malformed":
                    self.wfile.write(b"invalid-json\n")
                    return
                if model == "incomplete":
                    return
                self.wfile.write(b'{"done":true,"eval_count":7}\n')
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            pass


class ProviderTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()
        cls.url = "http://127.0.0.1:" + str(cls.server.server_port)

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()
        cls.thread.join()

    def setUp(self):
        Handler.calls.clear()
        self.provider = HTTPChatProvider(self.url, "test-secret-not-a-real-key")

    def test_json_content_type_can_contain_incremental_ollama_frames(self):
        Handler.release_json_stream.clear()
        stream=self.provider.stream(Generation("json-ndjson",[{"role":"user","content":"oi"}],timeout=10),threading.Event())
        try:
            first=next(stream)
            self.assertEqual(first.type,"delta")
            self.assertIn("JLScript",first.content)
            Handler.release_json_stream.set()
            self.assertEqual(list(stream)[-1].stats["eval_count"],7)
        finally:
            Handler.release_json_stream.set();stream.close()

    def test_complete_and_pretty_json_remain_supported(self):
        for model in ("json-full","json-pretty"):
            self.assertEqual("".join(e.content for e in self.generate(model)),"resposta completa")

    def test_reasoning_level_only_goes_to_ollama_protocol(self):
        request=Generation('valid',[],retries=0,reasoning='low')
        list(self.provider.stream(request,threading.Event()))
        self.assertEqual(Handler.calls[-1][1]['think'],'low')
        list(HTTPChatProvider(self.url,openai=True).stream(request,threading.Event()))
        self.assertNotIn('think',Handler.calls[-1][1])

    def generate(self, model="valid", **kwargs):
        return list(
            self.provider.stream(
                Generation(model, [{"role": "user", "content": "Oi"}], **kwargs),
                threading.Event(),
            )
        )

    def test_real_utf8_stream_and_bearer(self):
        events = self.generate()
        self.assertEqual(events[0].content, "Olá, **JLScript**!")
        self.assertEqual(events[-1].stats["eval_count"], 7)
        self.assertEqual(Handler.calls[0][2], "Bearer test-secret-not-a-real-key")

    def test_actual_models_only(self):
        self.assertEqual(self.provider.models(), ["real-test-model"])

    def test_http_errors_redacted(self):
        for status in (401, 403, 404, 405, 429, 500):
            with self.subTest(status=status), self.assertRaises(
                ProviderError
            ) as caught:
                self.generate(str(status), retries=0)
            self.assertNotIn("test-secret", str(caught.exception))
            self.assertIn(str(status), str(caught.exception))

    def test_405_fallback_sse(self):
        events = self.generate("fallback")
        self.assertEqual(
            [c[0] for c in Handler.calls], ["/api/chat", "/v1/chat/completions"]
        )
        self.assertEqual(events[0].content, "SSE resposta")

    def test_429_bounded_retry(self):
        self.generate("retry")
        self.assertEqual(len(Handler.calls), 2)

    def test_no_duplicate_after_partial_generation(self):
        with self.assertRaisesRegex(ProviderError, "não houve reenvio"):
            self.generate("incomplete")
        self.assertEqual(len(Handler.calls), 1)

    def test_empty_and_malformed_responses(self):
        for model in ("empty", "malformed"):
            with self.subTest(model=model), self.assertRaises(ProviderError):
                self.generate(model)

    def test_timeout(self):
        with self.assertRaises(ProviderError) as caught:
            self.generate("timeout", timeout=0.05)
        self.assertEqual(caught.exception.code, "timeout")

    def test_cancellation_during_socket_read(self):
        cancel = threading.Event()
        events = self.provider.stream(
            Generation("cancel", [{"role": "user", "content": "oi"}]), cancel
        )
        self.assertTrue(next(events).content)
        started = time.monotonic()
        cancel.set()
        with self.assertRaises(ProviderError) as caught:
            list(events)
        self.assertEqual(caught.exception.code, "cancelled")
        self.assertLess(time.monotonic() - started, 0.7)

    def test_insecure_remote_and_userinfo_rejected(self):
        for url in (
            "http://example.com",
            "https://secret@example.com",
            "https://example.com/?key=abc",
            "file:///x",
        ):
            with self.subTest(url=url), self.assertRaises(ProviderError):
                HTTPChatProvider(url)

    def test_model_not_invented(self):
        with self.assertRaises(ProviderError):
            self.generate("")
        self.assertFalse(Handler.calls)
