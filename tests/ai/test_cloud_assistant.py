"""No personal credentials or credits: injected model transport, real core/session/tool flow."""

import base64
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from dataclasses import replace
from unittest.mock import patch
from JLS_AI.core.assistant import Assistant
from JLS_AI.core.settings import SettingsManager
from JLS_AI.core.provider_settings import ProviderSettings, ProviderConfig
from JLS_AI.core.credentials import CredentialStore
from JLS_AI.core.conversations import Conversations
from JLS_AI.providers import StreamEvent, ProviderError
from JLS_AI.integration.vscode import VSCodeBridge
from JLS_AI.main import protocol, main

ROOT = Path(__file__).resolve().parents[2]


class Model:
    def __init__(self, text="Resposta gerada pelo modelo de teste."):
        self.requests = []
        self.text = text

    def stream(self, request, cancel):
        self.requests.append(request)
        yield StreamEvent("delta", self.text[:8])
        yield StreamEvent("delta", self.text[8:])
        yield StreamEvent("done", stats={"eval_count": 4})

    def models(self):
        return ["test-model"]


class CloudAssistantTests(unittest.TestCase):
    def setUp(self):
        from unittest.mock import patch
        clean = {k: v for k, v in os.environ.items()
                 if not k.upper().startswith(("JLS_AI_", "OLLAMA_"))}
        isolation = patch.dict(os.environ, clean, clear=True)
        isolation.start()
        self.addCleanup(isolation.stop)
        self.tmp = tempfile.TemporaryDirectory(prefix="jls-cloud-ação-")
        self.root = Path(self.tmp.name)
        self.settings = SettingsManager(
            self.root / "config.txt", workspace_root=self.root
        )
        self.model = Model()
        self.ai = Assistant(self.settings, provider=self.model)
        self.ai.preferences = replace(self.ai.preferences, model="test-model")

    def tearDown(self):
        self.ai.close()
        self.tmp.cleanup()

    def test_every_conversation_including_greeting_calls_model(self):
        for question in ["oi", "tudo bem?", "como criar uma variável?", "não entendi"]:
            result = self.ai.process(question, approved=True, session="same")
            self.assertEqual(result.text, self.model.text)
            self.assertEqual(result.provider, "ollama-cloud")
            self.assertNotIn("confidence", result.to_dict())
        self.assertEqual(len(self.model.requests), 4)

    def test_no_credentials_never_falls_back(self):
        ai = Assistant(self.settings)
        try:
            with patch.dict(os.environ, {"OLLAMA_API_KEY": ""}), self.assertRaises(
                ProviderError
            ) as caught:
                ai.process("Olá!", approved=True)
            self.assertEqual(caught.exception.code, "missing_key")
        finally:
            ai.close()

    def test_missing_model_and_consent(self):
        self.ai.preferences = replace(self.ai.preferences, model="")
        with self.assertRaises(ProviderError) as caught:
            self.ai.process("oi", approved=True)
        self.assertEqual(caught.exception.code, "invalid_model")
        self.ai.preferences = replace(self.ai.preferences, model="test-model")
        with self.assertRaises(ProviderError) as caught:
            self.ai.process("oi")
        self.assertEqual(caught.exception.code, "approval_required")
        self.assertFalse(self.model.requests)

    def test_history_is_forwarded_to_the_real_provider_contract(self):
        self.ai.process(
            "Estou criando uma função de soma.", approved=True, session="sum"
        )
        self.ai.process("Como retorno o resultado?", approved=True, session="sum")
        messages = self.model.requests[-1].messages
        self.assertEqual(
            [m["role"] for m in messages], ["system", "user", "assistant", "user"]
        )
        self.assertEqual(messages[1]["content"], "Estou criando uma função de soma.")
        self.assertIn("JLScript", messages[0]["content"])
        self.ai.clear_session("sum")
        self.assertFalse(self.ai.history.get("sum"))

    def test_context_limits_and_session_isolation(self):
        self.ai.process("Segredo da sessão A", approved=True, session="a")
        self.ai.process("Sessão B", approved=True, session="b")
        self.assertNotIn(
            "Segredo da sessão A", json.dumps(self.model.requests[-1].messages)
        )
        with self.assertRaises(ValueError):
            self.ai.process("x" * 18001, approved=True)
        with self.ai.history.generation("busy"):
            with self.assertRaises(ValueError):
                self.ai.process("oi", approved=True, session="busy")

    def test_no_fallback_when_provider_fails(self):
        def fail(*unused):
            raise ProviderError("Cota esgotada (429)", "http_429")
            yield

        self.model.stream = fail
        with self.assertRaises(ProviderError):
            self.ai.process("oi", approved=True, session="failure")
        self.assertTrue(self.ai.history.get("failure")[-1]["partial"])

    def test_provider_migration_removes_old_selection(self):
        for old in ["deterministic", "auto"]:
            self.settings.path.write_text(
                "otherModule=keep\naiProvidersV2="
                + json.dumps({"provider": old})
                + "\n",
                encoding="utf-8",
            )
            self.assertEqual(
                ProviderConfig(self.settings).load().provider, "ollama-cloud"
            )
            persisted = self.settings.path.read_text(encoding="utf-8")
            self.assertIn("otherModule=keep", persisted)
            self.assertNotIn('"provider":"' + old + '"', persisted)
        with self.assertRaises(ValueError):
            replace(ProviderSettings(), provider="deterministic").validate()

    def test_protocol_and_all_main_conversation_routes_share_assistant(self):
        with patch("JLS_AI.main.Assistant", return_value=self.ai), patch(
            "JLS_AI.main.ask",
            side_effect=lambda ai, m, **kw: ai.process(m, approved=True),
        ):
            for command, payload in [
                ("ask", "oi"),
                ("ask-b64", base64.b64encode("olá".encode()).decode()),
            ]:
                with patch("sys.stdout", io.StringIO()) as output:
                    self.assertEqual(main([command, payload, "--cloud-approved"]), 0)
                    self.assertIn("modelo de teste", output.getvalue())
            payload = base64.b64encode(
                json.dumps(
                    {"type": "ask", "message": "oi", "cloud_approved": True}
                ).encode()
            ).decode()
            with patch("sys.stdout", io.StringIO()) as output:
                self.assertEqual(protocol(payload), 0)
                doc = json.loads(output.getvalue())
                self.assertTrue(doc["sucesso"])
                self.assertEqual(doc["provider"], "ollama-cloud")
        self.assertEqual(len(self.model.requests), 3)

    def test_dpapi_real_roundtrip_and_safe_config(self):
        if os.name != "nt":
            self.skipTest("Windows DPAPI")
        self.ai.credentials.put("ollama-cloud", "fake-key-for-unit-tests")
        with patch.dict(os.environ, {"OLLAMA_API_KEY": ""}):
            self.assertEqual(
                self.ai.credentials.get("ollama-cloud"), "fake-key-for-unit-tests"
            )
        self.assertNotIn(
            b"fake-key",
            (self.ai.directory / "credentials/ollama-cloud.dpapi").read_bytes(),
        )
        self.ai.credentials.delete("ollama-cloud")

    def test_editor_completion_requires_consent_and_bounds_requests(self):
        bridge = VSCodeBridge(self.ai)
        with self.assertRaises(PermissionError):
            bridge.complete("va nome")
        result = bridge.complete("va nome", approved=True, now_ms=1000)
        self.assertEqual(result, self.model.text)
        self.assertEqual(bridge.complete("va nome", approved=True, now_ms=1100), result)
        self.assertEqual(bridge.complete("va outro", approved=True, now_ms=1100), "")
        self.assertEqual(len(self.model.requests), 1)

    def test_deleted_bot_is_not_an_importable_alternative(self):
        root = ROOT / "JLS_AI"
        for name in [
            "engine",
            "composer",
            "rule_engine",
            "intent",
            "confidence",
            "response_planner",
            "scoring",
        ]:
            self.assertFalse((root / "core" / (name + ".py")).exists())
        for name in ["responses.json", "rules.jsonl", "intents.json"]:
            self.assertFalse((root / "data" / name).exists())


if __name__ == "__main__":
    unittest.main()
