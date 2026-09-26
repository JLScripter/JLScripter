from __future__ import annotations

import unittest

from JLS_AI.core.engine import JLSAIEngine


class IntentTests(unittest.TestCase):
    def setUp(self) -> None:
        self.ai = JLSAIEngine(persist_memory=False)

    def assertIntent(self, message: str, expected: str) -> None:
        response = self.ai.process(message, debug=True)
        self.assertEqual(response.intent, expected, response.to_dict())

    def test_greetings(self) -> None:
        for message in ("oi", "ola", "iae", "opa", "fala"):
            with self.subTest(message=message):
                self.assertIntent(message, "saudacao")

    def test_actions_and_topics_are_separate(self) -> None:
        response = self.ai.process("mn como cria variavel?")
        self.assertEqual(response.intent, "criar_codigo")
        self.assertEqual(response.topic, "variavel")
        self.assertTrue(response.code_blocks)

        response = self.ai.process("como funciona switch?")
        self.assertEqual(response.intent, "explicacao")
        self.assertEqual(response.topic, "switch")

    def test_variable_question_with_common_typo(self) -> None:
        response = self.ai.process("como cria varivel?")
        self.assertEqual(response.intent, "criar_codigo")
        self.assertEqual(response.topic, "variavel")
        self.assertTrue(response.code_blocks)
        self.assertIn("va nome", response.text)

    def test_requested_initial_topics(self) -> None:
        cases = {
            "como cria funcao?": "funcao",
            "como funciona if?": "condicional",
            "como faz for?": "for",
            "como usa while?": "while",
            "como funciona switch?": "switch",
            "como importa biblioteca?": "import",
            "como cria servidor?": "servidor",
            "quais operadores existem?": "operador",
        }
        for message, topic in cases.items():
            with self.subTest(message=message):
                self.assertEqual(self.ai.process(message).topic, topic)

    def test_import_alias_uses_official_syntax(self) -> None:
        response = self.ai.process("como importar math com alias?")
        self.assertEqual(response.topic, "import")
        self.assertIn("import #math como calc", response.text)
        self.assertNotIn("importa #", response.text)
        self.assertNotIn("usar(#", response.text)

    def test_code_containing_oi_is_not_greeting(self) -> None:
        self.assertEqual(self.ai.process('mostrar("oi")').intent, "explicar_codigo")
        mixed = self.ai.process('por que mostrar("oi") nao funciona?')
        self.assertEqual(mixed.intent, "diagnosticar")
        self.assertIn("análise", mixed.text.casefold())

    def test_code_is_not_classified_as_social_conversation(self) -> None:
        response = self.ai.process('va tudo = "bem"')
        self.assertEqual(response.intent, "explicar_codigo")

    def test_code_actions_without_code_ask_for_context(self) -> None:
        self.assertIn("Envie", self.ai.process("arruma esse codigo").text)
        self.assertIn("Envie", self.ai.process("formata isso").text)


if __name__ == "__main__":
    unittest.main()
