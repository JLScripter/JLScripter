from __future__ import annotations

import unittest

from JLS_AI.core.engine import JLSAIEngine


class StyleKnowledgeTests(unittest.TestCase):
    def test_style_question_uses_style_knowledge(self) -> None:
        engine = JLSAIEngine(persist_memory=False)
        response = engine.process("como usar #style e style.juntar?")
        self.assertEqual(response.topic, "style")
        self.assertIn("style.juntar", response.text)
        self.assertIn("import #style", response.text)

    def test_style_diagnostics_are_known(self) -> None:
        engine = JLSAIEngine(persist_memory=False)
        response = engine.process("JL801")
        self.assertIn("JL801", response.text)
        self.assertIn("estilo", response.text.casefold())


if __name__ == "__main__":
    unittest.main()
