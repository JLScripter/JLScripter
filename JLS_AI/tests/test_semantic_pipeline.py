from __future__ import annotations

import unittest

from JLS_AI.core.engine import JLSAIEngine
from JLS_AI.language.code_detector import CodeDetector


class SemanticPipelineTests(unittest.TestCase):
    def setUp(self) -> None:
        self.ai = JLSAIEngine(persist_memory=False)
        self.detector = CodeDetector()

    def test_code_detector_distinguishes_chat_strings_and_mixed_input(self) -> None:
        self.assertFalse(self.detector.detect("oi").has_code)
        for value in ('"oi"', "'oi'", "'oi", 'mostrar("oi")', 'va oi = "teste"'):
            with self.subTest(value=value):
                self.assertTrue(self.detector.detect(value).has_code)
        mixed = self.detector.detect("pq mostrar('oi) da erro?")
        self.assertTrue(mixed.has_code)
        self.assertIn("por", self.ai.normalizer.normalize(mixed.natural_text).normalized)
        self.assertEqual(mixed.possible_error, "string_nao_finalizada")

    def test_informal_diagnostic_produces_semantic_tokens_and_rule(self) -> None:
        response = self.ai.process("mn pq meu for n funciona", debug=True)
        semantics = {
            item["semantic"] for item in response.debug["semantic_tokens"]
        }
        self.assertEqual(response.intent, "diagnosticar")
        self.assertEqual(response.topic, "for")
        self.assertGreaterEqual(response.confidence, 0.85)
        self.assertTrue(
            {"INFORMAL", "ASK_CAUSE", "TOPIC_FOR", "NEGATION", "EXECUTION_PROBLEM"}
            <= semantics
        )
        self.assertEqual(response.debug["selected_rule"], "R030_DIAGNOSE_TOPIC")
        self.assertIn("REL002_CAUSE_OF_FAILURE", response.debug["relations"])

    def test_greeting_rule_is_rejected_for_code(self) -> None:
        response = self.ai.process('mostrar("oi")', debug=True)
        greeting = next(
            item for item in response.debug["candidate_rules"] if item["rule"] == "R001_GREETING"
        )
        self.assertEqual(response.intent, "explicar_codigo")
        self.assertFalse(greeting["accepted"])
        self.assertNotEqual(response.intent, "saudacao")

    def test_false_positive_matrix(self) -> None:
        cases = {
            'mostrar("oi")': "explicar_codigo",
            'va oi = "teste"': "explicar_codigo",
            "'oi": "diagnosticar",
            '"oi"': "explicar_codigo",
            "pq meu codigo imprime oi?": "diagnosticar",
            "oi": "saudacao",
        }
        for message, expected in cases.items():
            with self.subTest(message=message):
                ai = JLSAIEngine(persist_memory=False)
                self.assertEqual(ai.process(message).intent, expected)

    def test_debug_contract_is_complete(self) -> None:
        debug = self.ai.process("como cria variavel?", debug=True).debug
        required = {
            "input", "normalized_input", "detected_code", "tokens",
            "semantic_tokens", "relations", "state", "pending_action",
            "topic", "intent", "candidate_rules", "selected_rule",
            "confidence", "knowledge_ids", "example_id", "response_template_ids",
        }
        self.assertTrue(required <= set(debug))

    def test_support_language_matrix(self) -> None:
        cases = [
            ("mn pq isso n funciona?", "diagnosticar", None, None),
            ("oq e let", "explicacao", "variavel", "let"),
            ("qual diferenca va ins", "explicar_diferenca", "variavel", "ins"),
            ("como retorna valor", "explicacao", "funcao", "return"),
            ("meu for n funciona", "diagnosticar", "for", "for"),
            ("corrige meu while", "corrigir_codigo", "while", "while"),
            ("me explica case", "explicacao", "switch", "case"),
        ]
        for message, intent, topic, subtopic in cases:
            with self.subTest(message=message):
                response = JLSAIEngine(persist_memory=False).process(message, debug=True)
                self.assertEqual(response.intent, intent)
                self.assertEqual(response.topic, topic)
                found_subtopics = {
                    token["subtopic"]
                    for token in response.debug["semantic_tokens"]
                    if token.get("subtopic")
                }
                if subtopic:
                    self.assertIn(subtopic, found_subtopics)


if __name__ == "__main__":
    unittest.main()
