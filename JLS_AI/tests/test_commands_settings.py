from __future__ import annotations

import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from JLS_AI.commands.parser import CommandParser
from JLS_AI.core.engine import JLSAIEngine


class CommandAndSettingsTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.path = Path(self.temp.name) / "config.txt"
        self.ai = JLSAIEngine(persist_memory=False, settings_path=self.path, workspace_root=Path(self.temp.name))

    def tearDown(self) -> None:
        self.temp.cleanup()

    def test_required_aliases_resolve_to_same_ids(self) -> None:
        pairs = [
            (".clear", ".limpar", "CMD_CLEAR"), (".status", ".estado", "CMD_STATUS"),
            (".code", ".codigo", "CMD_CODE"), (".fix", ".corrigir", "CMD_FIX"),
            (".help", ".ajuda", "CMD_HELP"),
        ]
        for first, second, expected in pairs:
            with self.subTest(command=first):
                self.assertEqual(self.ai.process(first).command_id, expected)
                self.assertEqual(self.ai.process(second).command_id, expected)

    def test_clear_bypasses_conversation_and_clears_only_session(self) -> None:
        self.ai.process("me explica funcao")
        response = self.ai.process(".clear")
        self.assertEqual(response.response_kind, "command")
        self.assertEqual(response.text, "Conversas e histórico limpos.")
        self.assertEqual(response.command_id, "CMD_CLEAR")
        self.assertFalse(self.ai.memory.turns)
        self.assertIsNone(self.ai.memory.context.ultimo_assunto)

    def test_unknown_command_uses_registry_fuzzy_match(self) -> None:
        response = self.ai.process(".claer")
        self.assertEqual(response.command_id, "CMD_UNKNOWN")
        self.assertIn("`.clear`", response.text)
        self.assertIn("`.limpar`", response.text)

        self.ai.process(".language en-US")
        english = self.ai.process(".claer")
        self.assertIn("`.clear` or `.limpar`", english.text)
        self.assertNotIn(" ou ", english.text)

    def test_dot_inside_jls_code_is_not_a_command(self) -> None:
        response = self.ai.process('mostrar(".clear")')
        self.assertNotEqual(response.response_kind, "command")
        self.assertNotEqual(response.command_id, "CMD_CLEAR")

    def test_debug_and_watch_are_reflected_by_status(self) -> None:
        self.ai.process(".debug 1")
        enabled = self.ai.process(".status")
        self.assertIn("Debug interno: ativo", enabled.text)
        self.ai.process(".debug 0")
        self.ai.process(".watch 0")
        disabled = self.ai.process(".status")
        self.assertIn("Debug interno: desligado", disabled.text)
        self.assertIn("Watcher: desligado", disabled.text)

    def test_profiles_filter_help_but_do_not_block_overrides(self) -> None:
        self.ai.process(".profile basic")
        basic = self.ai.process(".help")
        self.assertNotIn(".rules", basic.text)
        self.assertIn("Limpa somente a conversa", basic.text)
        self.assertIn("Uso: .clear", basic.text)
        override = self.ai.process(".debug 1")
        self.assertTrue(override.success if hasattr(override, "success") else override.confidence == 1.0)
        self.ai.process(".profile developer")
        developer = self.ai.process(".help")
        self.assertIn(".rules", developer.text)
        self.assertIn(".memory", developer.text)

    def test_boolean_aliases_and_diagnostic_enum(self) -> None:
        self.ai.process(".config agent_enabled desligar")
        self.assertFalse(self.ai.settings.feature("agent_enabled"))
        self.ai.process(".config agent_enabled ligar")
        self.assertTrue(self.ai.settings.feature("agent_enabled"))
        for value, expected in (("1", True), ("off", False), ("ligar", True), ("desligar", False)):
            self.ai.process(f".spinner {value}")
            self.assertEqual(self.ai.settings.feature("spinner"), expected)
        self.ai.process(".diagnosticos ambos")
        self.assertEqual(self.ai.settings.diagnostics, "both")
        self.ai.process(".diagnostics native")
        self.assertEqual(self.ai.settings.diagnostics, "native")

    def test_parser_supports_flags_without_executing_conversation(self) -> None:
        parsed = CommandParser().parse(".code --both --mode=preview arquivo.jls")
        self.assertEqual(parsed.name, ".code")
        self.assertTrue(parsed.flags["both"])
        self.assertEqual(parsed.flags["mode"], "preview")
        self.assertEqual(parsed.args, ["arquivo.jls"])

    def test_run_accepts_a_file_and_exports_command_result(self) -> None:
        source = Path(self.temp.name) / "hello.jls"
        source.write_text("mostrar('oi')\n", encoding="utf-8")
        self.ai.settings.set("read_file", "allow", confirmed=True)
        self.ai.settings.set("execute", "allow", confirmed=True)
        completed = SimpleNamespace(stdout="oi\n", stderr="", returncode=0)
        with patch("JLS_AI.commands.handlers.shutil.which", return_value="jls.exe"), \
             patch("JLS_AI.commands.handlers.subprocess.run", return_value=completed) as run:
            response = self.ai.process(f'.run "{source}"')

        self.assertEqual(response.text, "oi")
        self.assertTrue(response.command_success)
        self.assertTrue(response.to_dict()["command_success"])
        self.assertEqual(self.ai.memory.context.arquivo, str(source.resolve()))
        self.assertEqual(run.call_args.args[0][-1], str(source.resolve()))

    def test_failed_command_exports_failure_separately_from_protocol(self) -> None:
        response = self.ai.process(".comando-inexistente")
        self.assertFalse(response.command_success)
        self.assertFalse(response.to_dict()["command_success"])

    def test_clear_removes_persisted_histories_from_other_process_sessions(self) -> None:
        session_dir = Path(self.temp.name) / "sessions"
        with patch.dict("os.environ", {"JLS_AI_SESSION_DIR": str(session_dir)}):
            first = JLSAIEngine(
                session_id="process-a", settings_path=Path(self.temp.name) / "a-config.txt"
            )
            second = JLSAIEngine(
                session_id="process-b", settings_path=Path(self.temp.name) / "b-config.txt"
            )
            first.process("me explica funcao")
            second.process("como criar variavel")
            self.assertEqual(len(list(session_dir.glob("*.json"))), 2)

            cleared = first.process(".clear")
            self.assertEqual(cleared.text, "Conversas e histórico limpos.")

            reloaded = JLSAIEngine(
                session_id="process-b", settings_path=Path(self.temp.name) / "c-config.txt"
            )
            history = reloaded.process(".history")
            self.assertEqual(history.text, "Histórico vazio.")


if __name__ == "__main__":
    unittest.main()
