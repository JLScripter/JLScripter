from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from JLS_AI.core.engine import JLSAIEngine


class ConversationActTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.ai = JLSAIEngine(
            persist_memory=False,
            settings_path=Path(self.temp.name) / "config.txt",
        )

    def tearDown(self) -> None:
        self.temp.cleanup()

    def test_acknowledge_does_not_repeat_technical_topic(self) -> None:
        self.ai.process("me explica funcao")
        response = self.ai.process("entendi", debug=True)
        self.assertEqual(response.conversation_act, "ACKNOWLEDGE")
        self.assertEqual(response.intent, "conversation_acknowledge")
        self.assertEqual(response.topic, "funcao")
        self.assertFalse(response.code_blocks)
        self.assertNotIn("Funções podem usar", response.text)
        self.assertNotIn("```", response.text)
        self.assertTrue(response.self_check["passed"])

    def test_acknowledge_with_question_keeps_both_signals(self) -> None:
        self.ai.process("me explica funcao")
        response = self.ai.process("entendi, mas e retorne?", debug=True)
        self.assertEqual(response.conversation_act, "ACKNOWLEDGE")
        self.assertEqual(response.intent, "explicacao")
        self.assertEqual(response.topic, "funcao")
        self.assertEqual(response.subtopic, "return")
        self.assertIn("retorne", response.text)

    def test_english_acknowledge(self) -> None:
        response = self.ai.process("got it", debug=True)
        self.assertEqual(response.conversation_act, "ACKNOWLEDGE")
        self.assertEqual(response.language, "en-US")
        self.assertIn(response.text, {"Got it. 👍", "Understood.", "Sure, we can continue from there.", "Alright.", "Makes sense."})

    def test_clarify_repeat_continue_and_correct(self) -> None:
        original = self.ai.process("me explica switch")
        clarify = self.ai.process("nao entendi")
        repeated = self.ai.process("repete")
        continued = self.ai.process("continua")
        corrected = self.ai.process("nao foi isso")
        self.assertEqual(clarify.conversation_act, "CLARIFY")
        self.assertEqual(clarify.topic, "switch")
        self.assertNotEqual(clarify.text, original.text)
        self.assertEqual(repeated.conversation_act, "REPEAT")
        self.assertEqual(repeated.text, clarify.text)
        self.assertEqual(continued.conversation_act, "CONTINUE")
        self.assertEqual(continued.topic, "switch")
        self.assertEqual(corrected.conversation_act, "CORRECT")
        self.assertNotIn("switch/escolha recebe", corrected.text)

    def test_change_topic_opens_context_frame(self) -> None:
        self.ai.process("me explica variavel")
        response = self.ai.process("agora fala de api", debug=True)
        self.assertEqual(response.conversation_act, "CHANGE_TOPIC")
        self.assertEqual(response.topic, "api")
        self.assertEqual(response.intent, "explicacao")
        self.assertEqual(response.debug["state"]["pilha_contexto"][-1]["topic"], "variavel")

    def test_short_act_responses_rotate(self) -> None:
        first = self.ai.process("entendi")
        second = self.ai.process("saquei")
        self.assertNotEqual(first.text, second.text)


if __name__ == "__main__":
    unittest.main()
