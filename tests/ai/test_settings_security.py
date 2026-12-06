"""Shared native settings, workspace permissions and secrets remain protected."""

import json
import os
from pathlib import Path
import tempfile
import unittest
from JLS_AI.core.settings import SettingsManager, ensure_plain_path
from JLS_AI.core.permissions import PermissionManager


class SecurityTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.settings = SettingsManager(
            self.root / "config.txt", workspace_root=self.root
        )

    def tearDown(self):
        self.tmp.cleanup()

    def test_workspace_grants_require_confirmation(self):
        with self.assertRaises(PermissionError):
            self.settings.set("execute", "allow")
        self.settings.set("execute", "allow", confirmed=True)
        PermissionManager(self.settings).require("execute")
        another = SettingsManager(
            self.settings.path, workspace_root=self.root / "other"
        )
        with self.assertRaises(PermissionError):
            PermissionManager(another).require("execute")

    def test_deny_cannot_be_overridden(self):
        self.settings.set("read_file", "deny")
        with self.assertRaises(PermissionError):
            PermissionManager(self.settings).require("read_file", lambda op: True)

    def test_project_cannot_grant_its_own_access(self):
        with self.assertRaises(PermissionError):
            self.settings.set("read_file", "allow", "project", confirmed=True)

    def test_export_has_no_grants_or_provider_credentials(self):
        self.settings.path.write_text(
            "unrelated=keep\nsecret-token=not-exported\n", encoding="utf-8"
        )
        self.settings.load()
        destination = self.root / "export.json"
        self.settings.export_file(destination)
        text = destination.read_text(encoding="utf-8")
        self.assertNotIn("not-exported", text)
        self.assertNotIn("read_file", text)
        self.settings.set("colors", False)
        self.assertIn("unrelated=keep", self.settings.path.read_text())

    def test_import_cannot_escalate_permissions(self):
        p = self.root / "import.json"
        p.write_text(json.dumps({"schema": 1, "settings": {"execute": "allow"}}))
        with self.assertRaises(ValueError):
            self.settings.import_file(p, "global", confirmed=True)

    def test_unknown_obsolete_settings_are_rejected(self):
        for option in ["rule_inspector", "entity_memory", "profile", "auto_fix"]:
            with self.assertRaises(ValueError):
                self.settings.set(option, True)


if __name__ == "__main__":
    unittest.main()
