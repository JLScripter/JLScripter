import io
import json
import os
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from dataclasses import replace
from pathlib import Path
from unittest.mock import patch

from JLS_AI.agent.commands import CommandAgent
from JLS_AI.core.assistant import Assistant
from JLS_AI.core.maintenance import Maintenance
from JLS_AI.core.settings import SettingsManager
from JLS_AI.integration.provider_cli import interactive, manage
from JLS_AI.integration.terminal_ui import TerminalUI
from tests.ai.test_cloud_assistant import Model

ROOT = Path(__file__).resolve().parents[2]
EXE = Path(os.environ.get("JLS_EXECUTABLE", ROOT / "build/jls.exe"))


class TerminalAgentTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.settings = SettingsManager(
            self.root / "config.txt", workspace_root=self.root
        )
        self.model = Model()
        self.ai = Assistant(self.settings, provider=self.model)
        self.ai.preferences = self.ai.config.update(model="test-model")
        self.agent = CommandAgent(self.ai)

    def tearDown(self):
        self.ai.close()
        self.tmp.cleanup()

    def test_plan_is_generated_by_model_and_never_executes_itself(self):
        self.model.text = json.dumps(
            {"argv": ["jls", "--version"], "reason": "Conferir a versão."}
        )
        with patch("JLS_AI.agent.commands.run_runtime") as execute:
            plan = self.agent.propose("Veja a versão", approved=True)
        self.assertEqual(plan["argv"], ["jls", "--version"])
        execute.assert_not_called()
        self.assertEqual(self.ai.last_metadata["role"], "agent")

    def test_exact_command_confirmation_is_mandatory(self):
        with patch("JLS_AI.agent.commands.run_runtime") as execute:
            with self.assertRaises(PermissionError):
                self.agent.execute(["jls", "--version"])
            with self.assertRaises(PermissionError):
                self.agent.execute(["jls", "--version"], lambda op: False)
        execute.assert_not_called()

    def test_denied_workspace_cannot_be_overridden(self):
        self.settings.set("execute", "deny", scope="session", confirmed=True)
        with self.assertRaises(PermissionError):
            self.agent.execute(["jls", "--version"], lambda op: True)

    @unittest.skipUnless(EXE.is_file(), "Native runtime required")
    def test_real_native_command_and_nonzero_exit(self):
        with patch.dict(os.environ, {"JLS_EXECUTABLE": str(EXE)}):
            result = self.agent.execute(["jls", "--version"], lambda op: True)
            self.assertEqual(result.returncode, 0)
            self.assertIn("JLScript", result.stdout)
            (self.root / "bad.jls").write_text("mostrar(")
            result = self.agent.execute(
                ["jls", "--no-color", "lint", "bad.jls"], lambda op: True
            )
            self.assertNotEqual(result.returncode, 0)

    def test_invalid_control_characters_are_not_allowed_in_proposals(self):
        for argv in ([], ["echo", "a\nb"], ["echo", "\x1b[2J"], ["echo", "\u202eevil"]):
            with self.assertRaises(ValueError):
                self.agent.validate(argv)
        self.model.text = "nenhum JSON"
        with self.assertRaises(ValueError):
            self.agent.propose("execute", approved=True)

    def test_command_timeout_and_output_limit_are_enforced(self):
        with self.assertRaises(TimeoutError):
            self.agent.execute(
                [sys.executable, "-c", "import time;time.sleep(10)"],
                lambda op: True,
                timeout=1,
            )
        with self.assertRaises(ValueError):
            self.agent.execute(
                [sys.executable, "-c", 'print("x"*140000)'], lambda op: True
            )

    def test_configured_key_is_stripped_from_child_environment_and_output(self):
        from subprocess import CompletedProcess

        private = self.root / "ai-v2/.env"
        private.parent.mkdir(exist_ok=True)
        private.write_text("OLLAMA_API_KEY=example-private-key\n")
        fake = CompletedProcess([], 0, "example-private-key", "")
        with patch(
            "JLS_AI.agent.commands.run_runtime", return_value=fake
        ) as execute, patch.dict(os.environ, {"OLLAMA_API_KEY": "example-private-key"}):
            result = self.agent.execute([sys.executable, "--version"], lambda op: True)
        self.assertNotIn("OLLAMA_API_KEY", execute.call_args.kwargs["environment"])
        self.assertNotIn("example-private-key", result.stdout)

    def test_conversation_streams_without_spinner_or_repeated_consent(self):
        output = io.StringIO()
        with patch(
            "JLS_AI.integration.provider_cli.confirm", return_value=True
        ) as consent, patch(
            "builtins.input", side_effect=['oi "', "tudo bem?", "sair"]
        ), redirect_stdout(
            output
        ):
            self.assertEqual(interactive(self.ai), 0)
        self.assertEqual(consent.call_count, 1)
        text = output.getvalue()
        self.assertNotIn("Pensando", text)
        self.assertNotIn("Consultando", text)
        self.assertEqual(text.count("\nJLS AI\n\n"), 2)
        self.assertEqual(len(self.model.requests), 2)

    def test_clear_is_visual_without_deletion_or_model_requests(self):
        output = io.StringIO()
        with patch(
            "JLS_AI.integration.provider_cli.confirm", return_value=True
        ) as consent, patch(
            "builtins.input", side_effect=["clear", "limpar", "cls", "/clear", "sair"]
        ), patch.object(
            self.ai, "clear_session"
        ) as delete, patch.object(
            output, "isatty", return_value=True
        ), redirect_stdout(
            output
        ):
            self.assertEqual(interactive(self.ai), 0)
        self.assertEqual(consent.call_count, 1)
        delete.assert_not_called()
        self.assertFalse(self.model.requests)
        self.assertEqual(output.getvalue().count("\x1b[2J\x1b[3J\x1b[H"), 4)

    def test_current_memory_and_history_are_separate(self):
        self.ai.history.save("a", [{"role": "user", "content": "a"}])
        self.ai.history.save("b", [{"role": "user", "content": "b"}])
        maintenance = Maintenance(self.ai)
        maintenance.clear_current("a")
        self.assertFalse(self.ai.history.get("a"))
        self.assertTrue(self.ai.history.get("b"))
        self.assertEqual(maintenance.clear_history(), 1)
        self.assertEqual(maintenance.info()["conversations"], 0)

    def test_history_cannot_be_deleted_during_generation(self):
        with self.ai.history.generation("busy"), self.assertRaises(ValueError):
            Maintenance(self.ai).clear_history()

    def test_old_disk_history_can_be_cleaned_with_persistence_disabled(self):
        self.ai.history.save("old", [{"role": "user", "content": "old"}])
        self.ai.history.close()
        self.ai._history = None
        self.ai.preferences = replace(self.ai.preferences, persist_history=False)
        self.assertEqual(Maintenance(self.ai).info()["conversations"], 1)
        self.assertEqual(Maintenance(self.ai).clear_history(), 1)
        self.assertEqual(Maintenance(self.ai).info()["conversations"], 0)

    def test_cache_clear_preserves_history_configuration_and_weights(self):
        self.ai.history.save("keep", [{"role": "user", "content": "hello"}])
        weights = self.root / "model.gguf"
        weights.write_bytes(b"GGUF-not-a-real-model")
        private = self.root / "ai-v2/.env"
        private.parent.mkdir(exist_ok=True)
        private.write_text(
            "OLLAMA_API_KEY=example-private-key\nJLS_AI_PRIMARY_MODEL=model\n"
        )
        before = private.read_bytes()
        second = Assistant(self.settings)
        try:
            old = second.provider()
            Maintenance(self.ai).clear_cache()
            self.assertIsNot(old, second.provider())
            self.assertEqual(private.read_bytes(), before)
            self.assertTrue(weights.exists())
            self.assertTrue(self.ai.history.get("keep"))
        finally:
            second.close()

    def test_color_and_speed_settings_have_real_consumers(self):
        with redirect_stdout(io.StringIO()):
            manage(self.ai, "config", ["colors", "off"])
        self.assertFalse(self.settings.get("colors"))
        with redirect_stdout(io.StringIO()):
            manage(self.ai, "config", ["speed", "fast"])
        self.ai.process("oi", approved=True)
        self.assertLessEqual(self.model.requests[-1].max_tokens, 512)
        with redirect_stdout(io.StringIO()):
            manage(self.ai, "config", ["speed", "quality"])
        self.ai.process("mais detalhes", approved=True)
        self.assertEqual(self.model.requests[-1].max_tokens, 2048)

    def test_terminal_colors_and_line_breaks_are_rendered(self):
        class TTY(io.StringIO):
            def isatty(self):
                return True

        output = TTY()
        self.settings.set("colors", True)
        with patch("sys.stdout", output), patch.dict(os.environ, {"NO_COLOR": ""}):
            ui = TerminalUI(self.ai)
            ui.header()
            ui.reply("oi", "colors", True)
        text = output.getvalue()
        self.assertIn("\033[1;36mJLS AI", text)
        self.assertIn("\n\n", text)


if __name__ == "__main__":
    unittest.main()
