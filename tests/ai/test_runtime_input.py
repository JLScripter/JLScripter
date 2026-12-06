import io
import os
from pathlib import Path
import tempfile
import time
import unittest
from unittest.mock import patch

from JLS_AI.core.permissions import PermissionManager
from JLS_AI.core.settings import SettingsManager
from JLS_AI.integration.runtime_input import run_runtime

ROOT = Path(__file__).resolve().parents[2]
RUNTIME = Path(os.environ.get("JLS_EXECUTABLE", ROOT / "build/jls.exe"))


class PermissionApproval(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.settings = SettingsManager(
            self.root / "config.txt", workspace_root=self.root
        )

    def test_ask_approval_is_one_call_not_a_saved_permission(self):
        manager = PermissionManager(self.settings)
        manager.require("execute", lambda operation: operation == "execute")
        self.assertEqual(self.settings.get("execute"), "ask")
        self.assertFalse(self.settings.path.exists())
        with self.assertRaises(PermissionError):
            manager.require("execute")

    def test_denial_never_calls_approval(self):
        self.settings.set("execute", "deny", confirmed=True)
        called = []
        with self.assertRaises(PermissionError):
            PermissionManager(self.settings).require(
                "execute", lambda operation: called.append(operation) or True
            )
        self.assertEqual(called, [])

    def test_approval_requires_explicit_boolean_true(self):
        for answer in (False, None, "yes", ""):
            with self.assertRaises(PermissionError):
                PermissionManager(self.settings).require(
                    "execute", lambda operation: answer
                )


@unittest.skipUnless(RUNTIME.is_file(), "Build the real JLScript runtime first")
class RealRuntimeChannel(unittest.TestCase):
    def run_fixture(self, fixture, responses, timeout=5):
        errors = io.StringIO()
        with patch.dict(os.environ, {"JLS_AI_INPUT_TOKEN": "a" * 32}), patch(
            "sys.stdin", responses
        ), patch("sys.stderr", errors):
            result = run_runtime(
                [str(RUNTIME), "--no-color", "run", str(ROOT / fixture)],
                cwd=str(ROOT),
                timeout=timeout,
            )
        return result, errors.getvalue()

    def test_sequential_input_and_password_with_real_runtime(self):
        result, frames = self.run_fixture(
            "tests/e2e/runtime/io/input_sequence_test.jls",
            io.StringIO("João 🧪\n\nvalor-teste\n"),
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("PRIMEIRO=João 🧪", result.stdout)
        self.assertIn("SEGUNDO=\n", result.stdout.replace("\r\n", "\n"))
        self.assertIn('"password": true', frames)
        self.assertEqual(frames.count("JLS_INPUT"), 3)
        self.assertNotIn("JLS_INPUT", result.stderr)

    def test_eof_is_an_error_not_an_empty_answer(self):
        result, _ = self.run_fixture(
            "tests/e2e/runtime/io/chat_cached_test.jls", io.StringIO("")
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("InputError", result.stdout + result.stderr)

    def test_waiting_for_user_does_not_consume_runtime_timeout(self):
        class DelayedInput(io.StringIO):
            def readline(self, *args):
                time.sleep(1.5)
                return super().readline(*args)

        result, frames = self.run_fixture(
            "tests/e2e/runtime/io/chat_cached_test.jls",
            DelayedInput("Lucas\n"),
            timeout=1,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("RESPOSTA=Lucas", result.stdout)
        self.assertEqual(frames.count("JLS_INPUT"), 1)


if __name__ == "__main__":
    unittest.main()
