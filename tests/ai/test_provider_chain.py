import json
import os
import tempfile
import threading
import unittest
from dataclasses import replace
from pathlib import Path
from unittest.mock import patch, Mock

from JLS_AI.core.assistant import Assistant
from JLS_AI.core.provider_environment import (
    read_environment,
    env_path,
    select_env_file,
    update_env_file,
    resolve_file,
)
from JLS_AI.core.provider_settings import ProviderSettings
from JLS_AI.core.settings import SettingsManager
from JLS_AI.integration.vscode import VSCodeBridge
from JLS_AI.providers import Generation, ProviderError, StreamEvent
from JLS_AI.providers.gguf import GGUFProvider, GGUFPool
from JLS_AI.providers.routing import Candidate, ProviderChain, build_chain


class Model:
    def __init__(self, text="modelo", error=None, partial=False):
        self.text, self.error, self.partial = text, error, partial
        self.calls = []

    def stream(self, request, cancel):
        self.calls.append(request)
        if self.partial:
            yield StreamEvent("delta", "parcial")
        if self.error:
            raise ProviderError("falha de teste", self.error)
        yield StreamEvent("delta", self.text)
        yield StreamEvent("done", stats={"tokens": 3})


class ChainTests(unittest.TestCase):
    def setUp(self):
        from unittest.mock import patch
        clean = {k: v for k, v in os.environ.items()
                 if not k.upper().startswith(("JLS_AI_", "OLLAMA_"))}
        isolation = patch.dict(os.environ, clean, clear=True)
        isolation.start()
        self.addCleanup(isolation.stop)
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.settings = SettingsManager(
            self.root / "config.txt", workspace_root=self.root
        )

    def tearDown(self):
        self.tmp.cleanup()

    def chain(self, *models, role="chat"):
        return ProviderChain(
            [
                Candidate(name, name + "-model", model)
                for name, model in zip(("primary", "secondary", "local"), models)
            ],
            role,
        )

    def test_quota_then_expired_plan_then_local_preserves_request_and_role(self):
        a, b, c = (
            Model(error="http_429"),
            Model(error="http_402"),
            Model("local real contract"),
        )
        request = Generation("unused", [{"role": "user", "content": "va nome"}])
        events = list(
            self.chain(a, b, c, role="code").stream(request, threading.Event())
        )
        self.assertEqual("".join(e.content for e in events), "local real contract")
        self.assertEqual(events[-1].stats["provider"], "local")
        self.assertEqual(events[-1].stats["role"], "code")
        for model in (a, b, c):
            self.assertEqual(model.calls[0].messages, request.messages)
        self.assertEqual(c.calls[0].model, "local-model")

    def test_does_not_mix_after_first_token(self):
        a, b = Model(error="network", partial=True), Model()
        with self.assertRaises(ProviderError):
            list(self.chain(a, b).stream(Generation("x", []), threading.Event()))
        self.assertFalse(b.calls)

    def test_cancellation_and_invalid_response_never_fall_back(self):
        for code in ("cancelled", "invalid_response", "response_limit"):
            a, b = Model(error=code), Model()
            with self.assertRaises(ProviderError):
                list(self.chain(a, b).stream(Generation("x", []), threading.Event()))
            self.assertFalse(b.calls)

    def test_primary_success_does_not_load_local(self):
        a, b = Model(), Model(error="local_unavailable")
        list(self.chain(a, b).stream(Generation("x", []), threading.Event()))
        self.assertFalse(b.calls)

    def test_environment_roles_and_credentials_are_isolated(self):
        values = {
            "OLLAMA_API_KEY": "primary-secret",
            "JLS_AI_PRIMARY_MODEL": "talk",
            "JLS_AI_PRIMARY_CODE_MODEL": "coder",
            "JLS_AI_PRIMARY_AGENT_MODEL": "agent",
            "JLS_AI_SECONDARY_ENDPOINT": "https://backup.example/v1",
            "JLS_AI_SECONDARY_API_KEY": "secondary-secret",
            "JLS_AI_SECONDARY_MODEL": "reserve",
            "JLS_AI_GGUF_CHAT_MODEL": str(self.root / "talk.gguf"),
            "JLS_AI_GGUF_CODE_MODEL": str(self.root / "code.gguf"),
        }
        credential = Mock()
        credential.get.return_value = "dpapi-secret"
        for role, model in (("chat", "talk"), ("code", "coder"), ("agent", "agent")):
            chain = build_chain(values, ProviderSettings(), credential, role)
            self.assertEqual(chain.candidates[0].model, model)
            self.assertEqual(chain.candidates[1].provider.key, "secondary-secret")
            self.assertEqual(
                chain.candidates[-1].provider.model,
                self.root / ("code.gguf" if role == "code" else "talk.gguf"),
            )
        changed = {**values, "JLS_AI_PRIMARY_ENDPOINT": "https://other.example"}
        chain = build_chain(changed, ProviderSettings(), credential)
        self.assertEqual(chain.candidates[0].name, "secondary")
        self.assertFalse(credential.get.called)

    def test_invalid_remote_endpoint_does_not_receive_key(self):
        credential = Mock()
        credential.get.return_value = ""
        for endpoint in ("http://127.0.0.1:1234", "https://user:pass@host.example"):
            with self.assertRaises(ProviderError):
                build_chain(
                    {
                        "JLS_AI_SECONDARY_ENDPOINT": endpoint,
                        "JLS_AI_SECONDARY_API_KEY": "key",
                        "JLS_AI_SECONDARY_MODEL": "model",
                    },
                    ProviderSettings(),
                    credential,
                )

    def test_env_precedence_literal_values_and_no_project_lookup(self):
        path = env_path(self.settings)
        path.parent.mkdir(parents=True)
        path.write_text(
            'OLLAMA_API_KEY="from-file"\nJLS_AI_PRIMARY_MODEL=test # comment\nJLS_AI_LLAMA_SERVER=C:/my dir/llama-server.exe\nJLS_AI_SECONDARY_API_KEY=$(not-executed)\n'
        )
        with patch.dict(os.environ, {"OLLAMA_API_KEY": "from-process"}):
            values = read_environment(self.settings)
        self.assertEqual(values["OLLAMA_API_KEY"], "from-process")
        self.assertEqual(values["JLS_AI_PRIMARY_MODEL"], "test")
        self.assertEqual(values["JLS_AI_SECONDARY_API_KEY"], "$(not-executed)")
        self.assertEqual(values["JLS_AI_LLAMA_SERVER"], "C:/my dir/llama-server.exe")
        path.write_text("invalid-private-secret")
        with self.assertRaises(ValueError) as error:
            read_environment(self.settings)
        self.assertNotIn("private-secret", str(error.exception))

    def test_explicit_project_env_selection_and_empty_process_variable(self):
        path = self.root / "project" / ".env"
        path.parent.mkdir()
        path.write_text("OLLAMA_API_KEY=file-secret\n")
        select_env_file(self.settings, path)
        with patch.dict(os.environ, {"OLLAMA_API_KEY": ""}):
            self.assertEqual(
                read_environment(self.settings)["OLLAMA_API_KEY"], "file-secret"
            )
        self.assertEqual(env_path(self.settings).resolve(), path.resolve())
        update_env_file(
            self.settings, {"JLS_AI_GGUF_CHAT_MODEL": "models/my model.gguf"}
        )
        values = read_environment(self.settings)
        self.assertEqual(
            resolve_file(
                values["JLS_AI_GGUF_CHAT_MODEL"], values["JLS_AI_ENV_DIRECTORY"]
            ).resolve(),
            (path.parent / "models/my model.gguf").resolve(),
        )
        self.assertEqual(
            resolve_file((path.parent / "my model.gguf").as_uri(), path.parent),
            path.parent / "my model.gguf",
        )
        with self.assertRaises(ValueError):
            select_env_file(self.settings, self.root / ".env.example")

    def test_full_chat_urls_are_normalized_and_keys_are_never_model_names(self):
        credential = Mock()
        credential.get.return_value = ""
        chain = build_chain(
            {
                "OLLAMA_API_KEY": "secret-value",
                "JLS_AI_PRIMARY_MODEL": "model",
                "JLS_AI_PRIMARY_ENDPOINT": "https://ollama.com/api/chat",
            },
            ProviderSettings(),
            credential,
        )
        self.assertEqual(chain.candidates[0].provider.url.path, "")
        chain = build_chain(
            {
                "JLS_AI_SECONDARY_API_KEY": "backup",
                "JLS_AI_SECONDARY_MODEL": "model",
                "JLS_AI_SECONDARY_ENDPOINT": "https://backup.example/v1/chat/completions",
            },
            ProviderSettings(),
            credential,
        )
        self.assertEqual(chain.candidates[0].provider.url.path, "/v1")
        with self.assertRaises(ProviderError) as error:
            build_chain(
                {
                    "OLLAMA_API_KEY": "secret-value",
                    "JLS_AI_PRIMARY_MODEL": "secret-value",
                },
                ProviderSettings(),
                credential,
            )
        self.assertNotIn("secret-value", str(error.exception))

    def test_public_example_never_contains_populated_api_keys(self):
        example = Path(__file__).resolve().parents[2] / "JLS_AI" / ".env.example"
        for line in example.read_text(encoding="utf-8-sig").splitlines():
            key, sep, value = line.partition("=")
            if sep and key.strip().endswith("API_KEY") and value.strip():
                self.fail(
                    "O exemplo público contém uma credencial; mova-a para o .env privado."
                )

    def test_running_assistant_reloads_env_without_echoing_credentials(self):
        path = env_path(self.settings)
        path.parent.mkdir(parents=True)
        path.write_text(
            "OLLAMA_API_KEY=first-secret\nJLS_AI_PRIMARY_MODEL=first-model\n"
        )
        ai = Assistant(self.settings)
        try:
            first = ai.provider()
            update_env_file(self.settings, {"JLS_AI_PRIMARY_MODEL": "second-model"})
            second = ai.provider()
            self.assertIsNot(first, second)
            self.assertEqual(second.candidates[0].model, "second-model")
            self.assertEqual(ai.status()["model"], "second-model")
            self.assertNotIn("first-secret", json.dumps(ai.status()))
        finally:
            ai.close()

    def test_actual_assistant_reports_selected_model_without_saving_inline_code(self):
        ai = Assistant(
            self.settings, provider=self.chain(Model(error="http_503"), Model("backup"))
        )
        ai.preferences = replace(ai.preferences, model="test")
        try:
            response = ai.process("oi", approved=True)
            self.assertEqual(
                (response.provider, response.model), ("secondary", "secondary-model")
            )
            ai._provider = self.chain(
                Model('{"text":"mostrar(1)","replace_line":true}')
            )
            reference = '{"language":"JLScript","relevantBuiltinSignatures":["mostrar(...valores)"]}'
            suggestion = VSCodeBridge(ai).suggest(
                "mostra(1)", language_context=reference, approved=True
            )
            self.assertTrue(suggestion["replace_line"])
            self.assertEqual(suggestion["text"], "mostrar(1)")
            prompt = ai._provider.candidates[0].provider.calls[-1].messages[-1]["content"]
            self.assertIn("relevantBuiltinSignatures", prompt)
            self.assertIn("mostrar(...valores)", prompt)
            ai._provider = self.chain(Model('{"text":"mostrar(1)","replace_line":true}'))
            VSCodeBridge(ai).suggest("mostr(1)", approved=True, target_language="jls")
            prompt = json.loads(ai._provider.candidates[0].provider.calls[-1].messages[-1]["content"])
            self.assertIn("mostrar", prompt["jlscript_reference"])
            self.assertTrue(json.loads(prompt["jlscript_reference"])["syntax"])
            self.assertEqual(len(ai.history.list()), 1)
        finally:
            ai.close()

    def test_gguf_starts_only_owned_loopback_process_and_closes_it(self):
        model = self.root / "local.gguf"
        model.write_bytes(b"GGUFtest")
        binary = self.root / "llama-server.exe"
        binary.touch()
        process = Mock()
        process.poll.return_value = None
        with patch(
            "JLS_AI.providers.gguf.subprocess.Popen", return_value=process
        ) as spawn, patch("JLS_AI.providers.gguf.HTTPChatProvider") as http:
            http.return_value.models.return_value = ["jls-code"]
            http.return_value.stream.return_value = iter(
                [StreamEvent("delta", "result"), StreamEvent("done")]
            )
            provider = GGUFProvider(str(binary), str(model), "jls-code")
            events = list(
                provider.stream(
                    Generation("jls-code", [], timeout=2), threading.Event()
                )
            )
            self.assertEqual(events[0].content, "result")
            args = spawn.call_args.args[0]
            self.assertEqual(args[args.index("--host") + 1], "127.0.0.1")
            self.assertIn(str(model), args)
            self.assertNotIn("OLLAMA_API_KEY", spawn.call_args.kwargs["env"])
            provider.close()
            process.terminate.assert_called_once()

    def test_invalid_gguf_does_not_spawn(self):
        model = self.root / "bad.gguf"
        model.write_bytes(b"not gguf")
        binary = self.root / "llama-server.exe"
        binary.touch()
        with patch(
            "JLS_AI.providers.gguf.subprocess.Popen"
        ) as spawn, self.assertRaises(ProviderError):
            list(
                GGUFProvider(str(binary), str(model), "jls-chat").stream(
                    Generation("jls-chat", []), threading.Event()
                )
            )
        spawn.assert_not_called()

    def test_only_one_local_role_keeps_its_model_loaded(self):
        pool = GGUFPool()
        chat, code = Mock(), Mock()
        cancel = threading.Event()
        with pool.lease(chat, cancel):
            pass
        with pool.lease(chat, cancel):
            pass
        chat.close.assert_not_called()
        with pool.lease(code, cancel):
            pass
        chat.close.assert_called_once()
        code.close.assert_not_called()

    def test_failed_provider_cools_down_between_suggestions(self):
        primary, backup = Model(error="http_429"), Model()
        chain = self.chain(primary, backup)
        for unused in range(2):
            list(chain.stream(Generation("x", []), threading.Event()))
        self.assertEqual(len(primary.calls), 1)
        self.assertEqual(len(backup.calls), 2)


if __name__ == "__main__":
    unittest.main()
