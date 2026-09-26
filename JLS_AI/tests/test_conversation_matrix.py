from __future__ import annotations

import unittest

from JLS_AI.core.engine import JLSAIEngine


class ConversationMatrixTests(unittest.TestCase):
    def setUp(self) -> None:
        self.ai = JLSAIEngine(persist_memory=False)

    def test_required_question_matrix(self) -> None:
        cases = [
            ("mn como cria variavel?", "criar_codigo", "variavel"),
            ("como faco uma variavel?", "criar_codigo", "variavel"),
            ("pra que serve va?", "explicar_finalidade", "variavel"),
            ("pra que serve ins?", "explicar_finalidade", "ins"),
            ("como cria funcao?", "criar_codigo", "funcao"),
            ("como funciona if?", "explicacao", "condicional"),
            ("como faz for?", "criar_codigo", "for"),
            ("como usa while?", "explicar_uso", "while"),
            ("como funciona switch?", "explicacao", "switch"),
            ("me explica esse erro JL003", "erro_sintaxe", "erro_sintaxe"),
            ("oq e JL101?", "erro", "erro"),
            ("pq meu codigo nao funciona?", "diagnosticar", "erro"),
            ("arruma esse codigo", "corrigir_codigo", None),
            ("formata isso", "formatar_codigo", None),
        ]
        for message, intent, topic in cases:
            with self.subTest(message=message):
                response = self.ai.process(message)
                self.assertEqual(response.intent, intent, response.to_dict())
                if topic is not None:
                    self.assertEqual(response.topic, topic, response.to_dict())

    def test_low_confidence_fallback_does_not_invent(self) -> None:
        response = self.ai.process("banana espacial translucida")
        self.assertEqual(response.intent, "fallback")
        self.assertEqual(response.confidence_level, "baixa")
        self.assertIn("não", response.text.casefold())

    def test_response_variation_preserves_meaning(self) -> None:
        first = self.ai.process("oi")
        second = self.ai.process("oi")
        self.assertNotEqual(first.text, second.text)
        self.assertIn("JLScript", first.text + second.text)

    def test_social_conversation_and_contextual_reply(self) -> None:
        response = self.ai.process("tudo bem?")
        self.assertEqual(response.intent, "conversa_social")
        self.assertIn("?", response.text)
        self.assertNotIn("não consegui identificar", response.text.casefold())

        follow_up = self.ai.process("estou bem")
        self.assertEqual(follow_up.intent, "conversa_retorno_positivo")
        self.assertIn("?", follow_up.text)

    def test_social_negative_reply_is_understood(self) -> None:
        self.ai.process("como voce esta?")
        response = self.ai.process("mais ou menos")
        self.assertEqual(response.intent, "conversa_retorno_negativo")
        self.assertIn("JLScript", response.text)

    def test_identity_and_capabilities_have_specific_answers(self) -> None:
        identity = self.ai.process("quem e voce?")
        capabilities = self.ai.process("o que voce sabe fazer?")
        self.assertEqual(identity.intent, "identidade")
        self.assertIn("JLS AI", identity.text)
        self.assertEqual(capabilities.intent, "capacidades")
        self.assertIn("JLScript", capabilities.text)


if __name__ == "__main__":
    unittest.main()
