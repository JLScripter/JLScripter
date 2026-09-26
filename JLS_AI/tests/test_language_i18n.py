from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from JLS_AI.core.engine import JLSAIEngine


class LanguageAndI18nTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.ai = JLSAIEngine(persist_memory=False, settings_path=Path(self.temp.name) / "config.txt")

    def tearDown(self) -> None:
        self.temp.cleanup()

    def test_pt_and_en_converge_to_neutral_semantics(self) -> None:
        pt = self.ai.process("como criar uma variavel?", debug=True)
        en = self.ai.process("how do I create a variable?", debug=True)
        pt_semantics = {item["semantic"] for item in pt.debug["semantic_tokens"]}
        en_semantics = {item["semantic"] for item in en.debug["semantic_tokens"]}
        expected = {"ASK_HOW", "CREATE", "TOPIC_VARIABLE"}
        self.assertTrue(expected <= pt_semantics)
        self.assertTrue(expected <= en_semantics)
        self.assertEqual(pt.language, "pt-BR")
        self.assertEqual(en.language, "en-US")
        self.assertIn("Variables in JLScript", en.text)
        self.assertIn("va ", en.text)
        self.assertIn("mostrar(", en.text)

    def test_mixed_language_is_understood(self) -> None:
        response = self.ai.process("mn how faco um for loop?", debug=True)
        semantics = {item["semantic"] for item in response.debug["semantic_tokens"]}
        self.assertTrue({"ASK_HOW", "CREATE", "TOPIC_FOR"} <= semantics)
        self.assertEqual(response.topic, "for")

    def test_language_setting_controls_reply_but_not_code(self) -> None:
        self.ai.process(".language en-US")
        response = self.ai.process("como criar uma variavel?")
        self.assertEqual(response.language, "en-US")
        self.assertIn("Variables in JLScript", response.text)
        self.assertIn("mostrar(nome)", response.text)

    def test_diagnostic_title_is_localized_without_changing_its_id(self) -> None:
        self.ai.process(".language en-US")
        response = self.ai.process("explain JL003")
        self.assertEqual(response.language, "en-US")
        self.assertIn("JL003 — Syntax error: unterminated string", response.text)


if __name__ == "__main__":
    unittest.main()
