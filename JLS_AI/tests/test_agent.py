from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from JLS_AI.agent.agent import JLSAgent
from JLS_AI.agent.fixer import Fixer
from JLS_AI.core.knowledge import KnowledgeBase


class AgentTests(unittest.TestCase):
    def test_workspace_blocks_non_jls_and_writes(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "main.jls").write_text("mostrar('oi)", encoding="utf-8")
            (root / "note.txt").write_text("x", encoding="utf-8")
            data = Path(__file__).resolve().parents[1] / "data"
            fixer = Fixer(KnowledgeBase(data).documents["errors.json"])
            agent = JLSAgent(root, fixer=fixer)
            proposal = agent.propose_fix("main.jls", "JL003")
            self.assertEqual(proposal.corrected_code, "mostrar('oi')")
            self.assertEqual((root / "main.jls").read_text(encoding="utf-8"), "mostrar('oi)")
            with self.assertRaises(PermissionError):
                agent.workspace.read("note.txt")
            with self.assertRaises(PermissionError):
                agent.apply_fix("main.jls", proposal)


if __name__ == "__main__":
    unittest.main()
