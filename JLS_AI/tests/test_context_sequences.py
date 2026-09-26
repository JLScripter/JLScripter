from __future__ import annotations

import unittest

from JLS_AI.core.engine import JLSAIEngine


class ContextSequenceTests(unittest.TestCase):
    def setUp(self) -> None:
        self.ai = JLSAIEngine(persist_memory=False)

    def test_sequence_a_code_reference_and_example(self) -> None:
        first = self.ai.process("mostrar('oi)")
        second = self.ai.process("como arruma isso?")
        third = self.ai.process("outro exemplo")
        self.assertEqual(first.intent, "diagnosticar")
        self.assertIn("mostrar('oi')", first.text)
        self.assertEqual(second.intent, "corrigir_codigo")
        self.assertIn("mostrar('oi')", second.text)
        self.assertEqual(third.intent, "outro_exemplo")
        self.assertEqual(third.topic, "erro_sintaxe")
        self.assertIsNotNone(third.example_id)

    def test_sequence_b_switch_case_and_another_example(self) -> None:
        first = self.ai.process("como funciona switch?")
        second = self.ai.process("e case?")
        third = self.ai.process("me da outro exemplo")
        self.assertEqual(first.topic, "switch")
        self.assertEqual(second.topic, "switch")
        self.assertEqual(second.example_id, "FLOW_CASE_EX_001")
        self.assertEqual(third.example_id, "FLOW_CASE_EX_002")

    def test_sequence_c_variable_comparison_and_subtopics(self) -> None:
        responses = [
            self.ai.process("como cria variavel?"),
            self.ai.process("qual diferenca entre elas?"),
            self.ai.process("me mostra va"),
            self.ai.process("outro"),
            self.ai.process("outro"),
            self.ai.process("e ins?"),
        ]
        self.assertEqual(responses[1].intent, "explicar_diferenca")
        self.assertIn("`va`", responses[1].text)
        self.assertEqual(responses[2].example_id, "VAR_VA_EX_002")
        self.assertEqual(responses[3].example_id, "VAR_VA_EX_003")
        self.assertEqual(responses[4].example_id, "VAR_VA_EX_004")
        self.assertEqual(responses[5].topic, "ins")
        self.assertEqual(responses[5].example_id, "VAR_INS_EX_001")

    def test_pending_action_consumes_next_code_before_normal_classification(self) -> None:
        request = self.ai.process("analisa meu erro", debug=True)
        supplied = self.ai.process("mostrar('oi)", debug=True)
        self.assertEqual(request.intent, "diagnosticar")
        self.assertEqual(request.debug["pending_action"], "ANALYZE_ERROR")
        self.assertEqual(supplied.debug["selected_rule"], "R901_PENDING_TASK")
        self.assertEqual(supplied.intent, "diagnosticar")
        self.assertIsNone(supplied.debug["pending_action"])

    def test_string_fragment_after_code_never_becomes_greeting(self) -> None:
        self.ai.process("mostrar('oi);")
        response = self.ai.process("'oi", debug=True)
        self.assertEqual(response.intent, "diagnosticar")
        self.assertNotEqual(response.intent, "saudacao")
        self.assertIn("STRING_FRAGMENT", response.debug["detected_code"]["kind"])

    def test_pending_action_can_be_cancelled(self) -> None:
        first = self.ai.process("analisa meu erro", debug=True)
        cancelled = self.ai.process("deixa para la", debug=True)
        self.assertEqual(first.debug["pending_action"], "ANALYZE_ERROR")
        self.assertIsNone(cancelled.debug["pending_action"])
        self.assertIn("task_cancelled", cancelled.debug["context_reasons"])

    def test_pending_action_expires_after_three_incompatible_messages(self) -> None:
        self.ai.process("analisa meu erro")
        self.ai.process("obrigado")
        self.ai.process("tudo bem?")
        expired = self.ai.process("quem e voce?", debug=True)
        self.assertIsNone(expired.debug["pending_action"])
        self.assertIn("pending_action_expired", expired.debug["context_reasons"])

    def test_file_change_clears_pending_task_and_old_error(self) -> None:
        self.ai.process(
            "analisa esse erro",
            {"current_file": "old.jls", "diagnostics": [{"code": "JL003"}]},
        )
        changed = self.ai.process(
            "como cria variavel?",
            {"current_file": "new.jls", "current_code": "va nome = \"Ana\""},
            debug=True,
        )
        state = changed.debug["state"]
        self.assertEqual(state["arquivo"], "new.jls")
        self.assertIsNone(state["acao_pendente"])
        self.assertIsNone(state["erro_atual"])

    def test_action_reuses_current_code_without_explicit_reference(self) -> None:
        self.ai.process("mostrar('oi)")
        response = self.ai.process("como arruma?", debug=True)
        self.assertEqual(response.intent, "corrigir_codigo")
        self.assertIn("mostrar('oi')", response.text)
        self.assertIn("action_uses_current_code", response.debug["context_reasons"])

    def test_debug_text_exposes_human_readable_pipeline(self) -> None:
        response = self.ai.process("mn pq meu for n funciona", debug=True)
        self.assertIn("Tokens semânticos:", response.debug_text)
        self.assertIn("Regra selecionada:", response.debug_text)
        self.assertIn("R030_DIAGNOSE_TOPIC", response.debug_text)
        self.assertIn("Intent / Topic / Confidence:", response.debug_text)


if __name__ == "__main__":
    unittest.main()
