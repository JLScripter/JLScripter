"""Model-generated Copilot proposals plus real restricted interpreter execution."""

import os
from pathlib import Path
import tempfile
import unittest
from dataclasses import replace
from unittest.mock import patch
from JLS_AI.core.assistant import Assistant
from JLS_AI.core.settings import SettingsManager
from JLS_AI.agent.copilot import Copilot
from JLS_AI.providers import ProviderError
from tests.ai.test_cloud_assistant import Model

ROOT = Path(__file__).resolve().parents[2]
EXE = Path(os.environ.get("JLS_EXECUTABLE", ROOT / "build/jls.exe"))


class CopilotTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="jls-copilot-ação-")
        self.root = Path(self.tmp.name)
        self.env = patch.dict(
            os.environ,
            {
                "JLS_EXECUTABLE": str(EXE),
                "JLS_CONFIG_PATH": str(self.root / "config.txt"),
            },
        )
        self.env.start()
        self.model = Model()
        self.ai = Assistant(
            SettingsManager(self.root / "config.txt", workspace_root=self.root),
            provider=self.model,
        )
        self.ai.preferences = replace(self.ai.preferences, model="test-model")
        self.copilot = Copilot(self.ai)
        (self.root / "soma.jls").write_text(
            "func soma(a,b) { return a+b }\nmostrar(soma(10,5))", encoding="utf-8"
        )

    def tearDown(self):
        self.ai.close()
        self.env.stop()
        self.tmp.cleanup()

    def test_explain_and_complete_are_model_responses(self):
        result = self.copilot.explain("soma.jls", lambda op: True, cloud_approved=True)
        self.assertEqual(result.text, self.model.text)
        self.assertIn("func soma", self.model.requests[-1].messages[-1]["content"])
        self.copilot.complete("va nome", cloud_approved=True)
        self.assertIn("va nome", self.model.requests[-1].messages[-1]["content"])
        self.assertEqual(len(self.model.requests), 2)

    def test_no_file_upload_without_separate_consent(self):
        with self.assertRaises(ProviderError):
            self.copilot.explain("soma.jls", lambda op: True)
        self.assertFalse(self.model.requests)
        with self.assertRaises(PermissionError):
            self.copilot.explain("soma.jls", cloud_approved=True)

    def test_model_fix_is_diff_and_apply_requires_another_approval(self):
        path = self.root / "broken.jls"
        path.write_text('mostrar("oi)', encoding="utf-8")
        self.model.text = '```jls\nmostrar("oi")\n```'
        proposal = self.copilot.fix("broken.jls", lambda op: True, cloud_approved=True)
        self.assertIn("--- broken.jls", proposal["diff"])
        self.assertEqual(path.read_text(encoding="utf-8"), 'mostrar("oi)')
        with self.assertRaises(PermissionError):
            self.copilot.apply(proposal)
        path.write_text("changed", encoding="utf-8")
        with self.assertRaises(ValueError):
            self.copilot.apply(proposal, lambda op: True)
        path.write_text(proposal["before"], encoding="utf-8")
        self.copilot.apply(proposal, lambda op: True)
        self.assertEqual(path.read_text(encoding="utf-8"), proposal["after"])

    def test_workspace_validation_and_denied_execution(self):
        for path in ["../outside.jls", "code.ps1"]:
            with self.assertRaises(PermissionError):
                self.copilot.read(path, lambda op: True)
        with patch("JLS_AI.agent.copilot.subprocess.run") as started:
            with self.assertRaises(PermissionError):
                self.copilot.run("soma.jls", lambda op: False)
            started.assert_not_called()

    def test_real_analysis_execution_and_cloud_explanation(self):
        text, result = self.copilot.check("soma.jls", lambda op: True)
        self.assertTrue(result.official_validation, text)
        result = self.copilot.run("soma.jls", lambda op: True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), "15")
        response = self.copilot.explain_result(result, cloud_approved=True)
        self.assertEqual(response.text, self.model.text)
        self.assertIn('"stdout": "15', self.model.requests[-1].messages[-1]["content"])

    def test_real_errors_and_resource_limits(self):
        path = self.root / "error.jls"
        path.write_text("mostrar(naoExiste)", encoding="utf-8")
        result = self.copilot.run(path, lambda op: True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("JL001", result.stdout + result.stderr)
        path.write_text("enquanto(true) {}", encoding="utf-8")
        with self.assertRaises(TimeoutError):
            self.copilot.run(path, lambda op: True, timeout=0.2)
        path.write_text(
            'enquanto(true) { mostrar("' + "x" * 1000 + '") }', encoding="utf-8"
        )
        with self.assertRaisesRegex(ValueError, "Limite de saída"):
            self.copilot.run(path, lambda op: True, timeout=5)

    def test_external_capabilities_remain_blocked(self):
        path = self.root / "unsafe.jls"
        for code in [
            "import #file",
            "import #process",
            'api("https://example.com")',
            'system.executar("cmd")',
        ]:
            path.write_text(code, encoding="utf-8")
            result = self.copilot.run(path, lambda op: True)
            self.assertNotEqual(result.returncode, 0)


if __name__ == "__main__":
    unittest.main()
