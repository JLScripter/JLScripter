from __future__ import annotations

import unittest

from JLS_AI.core.context import AIContext
from JLS_AI.core.engine import JLSAIEngine


class EngineTests(unittest.TestCase):
    def setUp(self) -> None:
        self.ai = JLSAIEngine(persist_memory=False)

    def test_out_of_domain(self) -> None:
        for message in ("qual capital da Franca?", "faz codigo Python", "me explica Java"):
            with self.subTest(message=message):
                response = self.ai.process(message)
                self.assertEqual(response.intent, "fora_dominio")
                self.assertIn("JLScript", response.text)

    def test_known_and_unknown_diagnostic(self) -> None:
        known = self.ai.process("me explica esse erro JL003")
        self.assertIn("Erro de sintaxe", known.text)
        unknown = self.ai.process("oq e JL101?")
        self.assertIn("não existe", unknown.text)
        self.assertIn("JL101", unknown.text)

    def test_fix_unterminated_string_with_high_confidence(self) -> None:
        response = self.ai.process("pq isso ta dando JL003?\nmostrar('oi)")
        self.assertGreaterEqual(response.confidence, 0.9)
        self.assertEqual(response.code_blocks, ["mostrar('oi')"])

    def test_diagnostic_context_has_priority(self) -> None:
        context = AIContext(
            conteudo="mostrar('oi)",
            diagnosticos=[{"code": "JL003", "message": "String nao finalizada", "line": 1, "column": 9}],
        )
        response = self.ai.process("como arrumo isso?", context)
        self.assertEqual(response.intent, "erro_sintaxe")
        self.assertEqual(response.code_blocks, ["mostrar('oi')"])

    def test_short_memory_keeps_follow_up_topic(self) -> None:
        first = self.ai.process("como funciona va?")
        second = self.ai.process("e ins?")
        self.assertEqual(first.topic, "variavel")
        self.assertEqual(second.topic, "ins")
        self.assertIn("interpretador atual", second.text)

    def test_structured_response(self) -> None:
        payload = self.ai.process("como faz for?").to_dict()
        for key in ("text", "intent", "topic", "confidence", "confidence_level", "code_blocks", "suggestions", "sources"):
            self.assertIn(key, payload)


if __name__ == "__main__":
    unittest.main()
