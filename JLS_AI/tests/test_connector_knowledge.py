import unittest

from JLS_AI.core.engine import JLSAIEngine


class ConnectorKnowledgeTests(unittest.TestCase):
    def test_connector_topic_and_real_architecture(self) -> None:
        response = JLSAIEngine(persist_memory=False).process("como conectar meu Android por USB?")
        self.assertEqual(response.topic, "conector_mobile")
        text = response.text.casefold()
        self.assertIn("#connector", text)
        self.assertIn("adb", text)

    def test_jl701_is_known(self) -> None:
        response = JLSAIEngine(persist_memory=False).process("JL701")
        self.assertIn("conexão", response.text.casefold())


if __name__ == "__main__":
    unittest.main()
