import unittest

from JLS_AI.core.engine import JLSAIEngine


class UIKnowledgeTests(unittest.TestCase):
    def test_native_window_question_has_real_example(self) -> None:
        response = JLSAIEngine(persist_memory=False).process("como criar uma janela com #ui?")
        self.assertEqual(response.topic, "ui")
        self.assertIn("ui.janela()", response.text)
        self.assertIn("app.open()", response.text)
        self.assertIn("import [#ui, #style]", response.text)
        self.assertIn("device", response.text.lower())
        self.assertIn("style.class", response.text)
        self.assertIn("800px", response.text)


if __name__ == "__main__":
    unittest.main()
