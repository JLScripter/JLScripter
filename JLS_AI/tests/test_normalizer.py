from __future__ import annotations

import unittest
from pathlib import Path

from JLS_AI.core.knowledge import KnowledgeBase
from JLS_AI.core.normalizer import Normalizer


class NormalizerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        data = Path(__file__).resolve().parents[1] / "data"
        cls.normalizer = Normalizer(KnowledgeBase(data).abbreviations)

    def test_expands_informal_portuguese(self) -> None:
        result = self.normalizer.normalize("mn pq vc n mostra isso agr?")
        self.assertIn("mano por que voce nao mostra isso agora", result.normalized)

    def test_every_requested_abbreviation(self) -> None:
        cases = {
            "mn": "mano", "pq": "por que", "q": "que", "oq": "o que",
            "vc": "voce", "n": "nao", "nn": "nao", "tbm": "tambem",
            "agr": "agora", "blz": "beleza", "vlw": "valeu", "cm": "como", "ta": "esta",
        }
        for abbreviation, expected in cases.items():
            with self.subTest(abbreviation=abbreviation):
                self.assertEqual(self.normalizer.normalize(abbreviation).normalized, expected)

    def test_corrects_known_jlscript_spelling_mistakes(self) -> None:
        self.assertEqual(
            self.normalizer.normalize("como cria varivel?").normalized,
            "como cria variavel?",
        )
        self.assertEqual(
            self.normalizer.normalize("como declarar variveis?").normalized,
            "como declarar variaveis?",
        )

    def test_does_not_modify_code_or_string(self) -> None:
        code = 'mostrar("pq vc ta aqui")'
        result = self.normalizer.normalize(code)
        self.assertEqual(result.code_blocks, [code])
        self.assertNotIn("por que", result.normalized)

    def test_keeps_fenced_jls_as_code(self) -> None:
        result = self.normalizer.normalize("arruma:\n```jls\nva x = 1\nmostrar(x)\n```")
        self.assertEqual(result.code_blocks, ["va x = 1\nmostrar(x)"])
        self.assertTrue(result.has_code)


if __name__ == "__main__":
    unittest.main()
