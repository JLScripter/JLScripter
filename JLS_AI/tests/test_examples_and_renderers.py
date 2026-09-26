from __future__ import annotations

import re
import unittest
from collections import Counter

from JLS_AI.core.engine import JLSAIEngine
from JLS_AI.integration.renderers import PlainRenderer, TerminalRenderer, VSCodeRenderer


class ExampleAndRendererTests(unittest.TestCase):
    def test_twenty_variable_requests_do_not_repeat_examples(self) -> None:
        ai = JLSAIEngine(persist_memory=False)
        responses = [ai.process("me mostra exemplo de variavel") for _ in range(20)]
        example_ids = [response.example_id for response in responses]
        self.assertEqual(len(set(example_ids)), 20)
        self.assertNotIn(None, example_ids)
        self.assertEqual(max(Counter(response.text for response in responses).values()), 1)

    def test_example_cycle_restarts_only_after_exhaustion(self) -> None:
        ai = JLSAIEngine(persist_memory=False)
        ids = [ai.process("me mostra exemplo de va").example_id for _ in range(11)]
        self.assertEqual(len(set(ids[:10])), 10)
        self.assertEqual(ids[10], ids[0])

    def test_terminal_renderer_removes_fences_and_can_disable_ansi(self) -> None:
        response = JLSAIEngine(persist_memory=False).process("como cria variavel?")
        terminal = TerminalRenderer(ansi=False).render(response.sections)
        self.assertNotIn("```", terminal)
        self.assertIn('va nome = "Lucas"', terminal)
        self.assertNotRegex(terminal, re.compile(r"\x1b\["))

    def test_terminal_renderer_highlights_code_only_with_ansi(self) -> None:
        response = JLSAIEngine(persist_memory=False).process("como cria variavel?")
        colored = TerminalRenderer(ansi=True).render(response.sections)
        self.assertIn("\x1b[", colored)
        self.assertNotIn("```", colored)

    def test_plain_and_vscode_renderers_keep_structured_markdown(self) -> None:
        response = JLSAIEngine(persist_memory=False).process("como cria variavel?")
        plain = PlainRenderer().render(response.sections)
        vscode = VSCodeRenderer().render(response.sections)
        self.assertIn("```jls", plain)
        self.assertEqual(vscode["markdown"], plain)
        self.assertEqual(vscode["sections"], response.sections)


if __name__ == "__main__":
    unittest.main()
