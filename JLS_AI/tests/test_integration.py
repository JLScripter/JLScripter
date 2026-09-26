from __future__ import annotations

import base64
import json
import io
import unittest
from contextlib import redirect_stdout

from JLS_AI.core.context import AIContext
from JLS_AI.core.engine import JLSAIEngine
from JLS_AI.integration.jlshell import decode_request, encode_response
from JLS_AI.integration.vscode import VSCodeBridge
from JLS_AI.main import legacy_ask


class IntegrationTests(unittest.TestCase):
    def test_jlshell_protocol_contract(self) -> None:
        payload = {"type": "ask", "pergunta": "oi"}
        encoded = base64.b64encode(json.dumps(payload).encode()).decode()
        self.assertEqual(decode_request(encoded), payload)
        response = JLSAIEngine(persist_memory=False).process("oi")
        output = json.loads(encode_response(response))
        self.assertEqual(output["type"], "response")
        self.assertTrue(output["sucesso"])
        self.assertEqual(output["resposta"], response.text)

    def test_vscode_debounce_and_diagnostic_priority_data(self) -> None:
        bridge = VSCodeBridge(AIContext(), debounce_ms=350)
        first = bridge.handle({"type": "arquivo_alterado", "file": "main.jls", "content": "va x = 1"}, now_ms=1000)
        second = bridge.handle({"type": "arquivo_alterado", "file": "main.jls", "content": "va x = 2"}, now_ms=1100)
        diagnostic = bridge.handle({"type": "diagnostico_adicionado", "diagnostic": {"file":"main.jls","code":"JL001","line":1,"column":1,"length":1,"message":"Variavel nao encontrada"}}, now_ms=1110)
        self.assertTrue(first.analyze_now)
        self.assertFalse(second.analyze_now)
        self.assertTrue(diagnostic.analyze_now)
        self.assertEqual(bridge.context.diagnosticos[-1]["code"], "JL001")
        self.assertEqual(bridge.context.eventos[-1]["type"], "diagnostico_adicionado")
        self.assertEqual(bridge.context.eventos[-1]["code"], "JL001")

    def test_legacy_raw_question_base64_contract(self) -> None:
        encoded = base64.b64encode("como cria varivel?".encode("utf-8")).decode()
        output = io.StringIO()
        with redirect_stdout(output):
            exit_code = legacy_ask(encoded)
        self.assertEqual(exit_code, 0)
        self.assertIn("va nome", output.getvalue())


if __name__ == "__main__":
    unittest.main()
