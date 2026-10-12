from __future__ import annotations

import json
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from JLS_AI.agent.workspace import AuthorizedWorkspace
from JLS_AI.core.engine import JLSAIEngine
from JLS_AI.core.context import SessionStore, ShortMemory
from JLS_AI.core.permissions import PermissionManager
from JLS_AI.core.settings import SettingsManager
from JLS_AI.core.settings_schema import SETTINGS


class TypedSettingsTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.project = self.root / "project"
        self.project.mkdir()
        self.path = self.root / "config.txt"
        self.settings = SettingsManager(self.path, workspace_root=self.project)

    def tearDown(self):
        self.temp.cleanup()

    def reload(self, root=None):
        return SettingsManager(self.path, workspace_root=root or self.project)

    def test_precedence_and_origin(self):
        s = self.settings
        self.assertEqual(s.effective("language"), ("auto", "default"))
        s.set("language", "pt-BR")
        s.set("language", "en-US", "project")
        self.assertEqual(self.reload().effective("language"), ("en-US", "project"))
        s.set("language", "pt-BR", "session")
        s.set("language", "auto", "override")
        self.assertEqual(s.effective("language"), ("auto", "override"))
        s.temporary_overrides.clear()
        self.assertEqual(s.effective("language"), ("pt-BR", "session"))
        self.assertEqual(self.reload().effective("language"), ("en-US", "project"))

    def test_typed_validation_and_legacy_mapping(self):
        for key, value in (("language", "fr"), ("name", "bad\nname"), ("spinner", "maybe")):
            with self.assertRaises(ValueError):
                self.settings.set(key, value)
        self.settings.set("spinner", "não")
        self.settings.set("colors", False)
        self.assertFalse(self.reload().feature("spinner"))
        self.assertFalse(self.reload().feature("colors"))
        self.assertIn("noColor=1", self.path.read_text())
        with self.assertRaises(ValueError):
            self.settings.set("theme", "light", "project")

    def test_no_permission_by_default_profile_or_legacy_watch_flag(self):
        self.path.write_text("aiWatch=1\naiProfile=developer\naiPermissionRead=allow\n")
        s = self.reload()
        self.assertFalse(s.feature("watch", True))
        self.assertEqual(s.get("read_file"), "ask")
        with self.assertRaises(PermissionError):
            PermissionManager(s).require("read_file")
        with self.assertRaises(ValueError):
            s.set_feature("watch", True)

    def test_grants_scoped_and_session_disappears(self):
        s = self.settings
        with self.assertRaises(PermissionError):
            s.set("execute", "allow")
        with self.assertRaises(PermissionError):
            s.set("execute", "allow", "project", confirmed=True)
        s.set("execute", "allow", "session", confirmed=True)
        PermissionManager(s).require("execute")
        self.assertEqual(self.reload().get("execute"), "ask")
        s.set("read_file", "allow", confirmed=True)
        self.assertEqual(self.reload().get("read_file"), "allow")
        other = self.root / "other"
        other.mkdir()
        self.assertEqual(self.reload(other).get("read_file"), "ask")

    def test_project_cannot_escalate_even_after_another_setting_write(self):
        p = self.settings.project_path
        p.parent.mkdir(parents=True)
        p.write_text(json.dumps({"schema": 1, "settings": {"execute": "allow", "language": "en-US"}}))
        s = self.reload()
        self.assertEqual(s.get("execute"), "ask")
        self.assertTrue(s.issues)
        s.set("debug", True, "project")
        self.assertEqual(s.get("execute"), "ask")

    def test_unknown_values_and_interleaved_writes_are_preserved(self):
        self.path.write_text("providerToken=PRIVATE_DO_NOT_EXPORT\nfutureOption=value\n")
        first, second = self.reload(), self.reload()
        first.set("language", "en-US")
        second.set("spinner", False)
        text = self.path.read_text()
        self.assertIn("aiLanguage=en-US", text)
        self.assertIn("providerToken=PRIVATE_DO_NOT_EXPORT", text)
        self.assertFalse(self.reload().feature("spinner"))

    def test_export_allowlist_and_import_is_atomic_and_never_grants(self):
        self.path.write_text("apiKey=secret\naiEndpoint=https://private\n")
        s = self.reload()
        s.set("read_file", "allow", confirmed=True)
        export = self.root / "export.json"
        s.export_file(export)
        self.assertNotIn("secret", export.read_text())
        self.assertNotIn("allow", export.read_text())
        self.assertNotIn("private", export.read_text())
        with self.assertRaises(FileExistsError):
            s.export_file(export)
        bad = self.root / "bad.json"
        bad.write_text(json.dumps({"schema": 1, "settings": {"spinner": False, "execute": "allow"}}))
        before = self.path.read_bytes()
        with self.assertRaises(ValueError):
            s.import_file(bad, "global", confirmed=True)
        self.assertEqual(before, self.path.read_bytes())
        with self.assertRaises(PermissionError):
            s.import_file(export, "global")
        s.import_file(export, "global", confirmed=True)

    def test_save_failure_raises_and_rolls_back_in_memory(self):
        old = self.settings.get("language")
        with patch("JLS_AI.core.settings.atomic_write", side_effect=OSError("disk failure")):
            with self.assertRaises(OSError):
                self.settings.set("language", "en-US")
        self.assertEqual(self.settings.get("language"), old)
        self.assertFalse(Path(str(self.path) + ".lock").exists())

    def test_corrupt_file_does_not_leave_unsaved_grant_in_memory(self):
        self.path.write_bytes(b"\xff\xfeinvalid")
        s = self.reload()
        with self.assertRaises(ValueError):
            s.set("execute", "allow", confirmed=True)
        self.assertEqual(s.get("execute"), "ask")
        self.assertEqual(self.path.read_bytes(), b"\xff\xfeinvalid")

    def test_reset_preserves_unknown_settings_requires_confirmation(self):
        self.path.write_text("futureOption=keep\n")
        s = self.reload()
        s.set("read_file", "allow", confirmed=True)
        with self.assertRaises(PermissionError):
            s.reset("global")
        s.reset("global", confirmed=True)
        self.assertEqual(self.reload().get("read_file"), "ask")
        self.assertIn("futureOption=keep", self.path.read_text())

    def test_env_path_matches_native_priority(self):
        with patch.dict(os.environ, {"JLS_CONFIG_PATH": str(self.path), "JLS_AI_SETTINGS_PATH": str(self.root / "wrong.txt")}):
            self.assertEqual(SettingsManager(workspace_root=self.project).path, self.path)

    def test_default_denial_no_file_read_or_process_launch(self):
        source = self.project / "main.jls"
        source.write_text('mostrar("permission-real")')
        ai = JLSAIEngine(persist_memory=False, settings_path=self.path, workspace_root=self.project)
        with patch("JLS_AI.commands.handlers.subprocess.run") as launch:
            result = ai.process(f'.run "{source}"')
        self.assertFalse(result.command_success)
        self.assertIsNone(ai.memory.context.conteudo)
        launch.assert_not_called()

    def test_path_escape_sensitive_binary_and_size_are_rejected(self):
        workspace = AuthorizedWorkspace(self.project)
        outside = self.root / "outside.jls"
        outside.write_text("show(1)")
        with self.assertRaises(PermissionError):
            workspace.read(outside)
        for name, content in ((".env.jls", b"token"), ("secrets.jls", b"token"), ("binary.jls", b"\0bad"), ("huge.jls", b"x" * (1024 * 1024 + 1))):
            (self.project / name).write_bytes(content)
            with self.assertRaises(PermissionError):
                workspace.read(name)
        real = self.project / "main.jls"
        real.write_text("show(1)")
        alias = self.project / "link.jls"
        try:
            alias.symlink_to(real)
        except OSError:
            pass  # Windows without developer mode; junction integration tested separately.
        else:
            with self.assertRaises(PermissionError):
                workspace.read(alias)

    def test_catalog_unique_and_has_real_storage(self):
        self.assertEqual(len({s.key for s in SETTINGS}), len(SETTINGS))
        self.assertEqual(len({s.storage for s in SETTINGS}), len(SETTINGS))

    def test_legacy_profile_and_language_aliases_migrate_without_loss(self):
        self.path.write_text("aiProfile=basico\naiLanguage=en\n")
        s = self.reload()
        self.assertEqual(s.profile, "basic")
        self.assertEqual(s.language, "en-US")
        self.assertFalse(s.feature("entity_memory"))

    def test_clear_removes_only_owned_histories_not_other_json(self):
        directory = self.root / "history"
        directory.mkdir()
        first = SessionStore("first", directory)
        second = SessionStore("second", directory)
        first.save(ShortMemory())
        second.save(ShortMemory())
        other = directory / "user-settings.json"
        other.write_text('{"private":"keep"}')
        same_shape = directory / ("a" * 24 + ".json")
        same_shape.write_text('{"private":"keep"}')
        self.assertEqual(first.clear_all(), 2)
        self.assertTrue(other.is_file())
        self.assertTrue(same_shape.is_file())

    def test_windows_reparse_point_metadata_is_rejected(self):
        from types import SimpleNamespace
        from JLS_AI.core.settings import ensure_plain_path
        with patch.object(Path, "lstat", return_value=SimpleNamespace(st_file_attributes=0x400)):
            with self.assertRaises(PermissionError):
                ensure_plain_path(self.root / "link")


if __name__ == "__main__":
    unittest.main()
