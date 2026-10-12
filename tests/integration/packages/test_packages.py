"""Real CLI installs, archives, persistence, rollback, imports and SQLite.

Run with JLS_EXECUTABLE=<absolute jls.exe>. Every case has an isolated project,
registry and global cache; evidence remains under artifacts/packages/integration.
"""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import unittest
import uuid
import zipfile

REPO = Path(__file__).resolve().parents[3]
JLS = Path(os.environ.get("JLS_EXECUTABLE", str(REPO / "build/jls.exe"))).resolve()


class Packages(unittest.TestCase):
    def setUp(self):
        self.work = REPO / "artifacts/packages/integration" / uuid.uuid4().hex
        self.project = self.work / "project"
        self.project.mkdir(parents=True)
        # Explicit boundary: never inherit or alter the checkout's dependencies.
        (self.project / "jls.project").write_text("# Isolated package integration project.\n", encoding="utf8")
        self.registry = self.work / "registry"
        self.registry.mkdir()
        self.entries = []
        self.env = os.environ | {
            "JLS_NO_UPDATE_CHECK": "1", "JLS_PACKAGE_CACHE": str(self.work / "cache"),
            "JLS_CONFIG_PATH": str(self.work / "config.txt"),
            "JLS_HISTORY_PATH": str(self.work / "history"),
        }
        self.index = self.registry / "index.json"
        self.package("hello", "1.0.0", code='func greet(name) { return "Ola, " + name }\n')
        self.save()
        self.initial = self.snapshot()

    def package(self, name, version, *, dependencies=None, code="", **fields):
        metadata = dict(name=name, version=version, type="module", entry="main.jls",
                        jlsVersion=">=3.2.0", platforms=["any"], architectures=["any"],
                        dependencies=dependencies or {}, **fields)
        archive = self.registry / f"{name}-{version}.zip"
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("jls-package.json", json.dumps(metadata))
            z.writestr("main.jls", code)
        dist = dict(url=archive.name, sha256=hashlib.sha256(archive.read_bytes()).hexdigest(),
                    size=archive.stat().st_size)
        entry = metadata | dict(dist=dist)
        self.entries.append(entry)
        return entry

    def save(self):
        self.index.write_text(json.dumps(dict(schemaVersion=1, packages=self.entries)), encoding="utf8")

    def run_jls(self, *args, answer="", ok=True, registry=True, cwd=None):
        command = [str(JLS), "--no-color", *args]
        if registry:
            command += ["--registry", str(self.index)]
        result = subprocess.run(command, input=answer, capture_output=True, text=True,
                                encoding="utf8", errors="replace", env=self.env,
                                cwd=cwd or self.project, timeout=45)
        (self.work / "last-output.txt").write_text(result.stdout + result.stderr, encoding="utf8")
        if ok:
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        else:
            self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        return result.stdout + result.stderr

    def snapshot(self):
        return {p.relative_to(self.project).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
                for p in self.project.rglob("*") if p.is_file()}

    def test_dry_run_and_cancel_modify_nothing(self):
        before = self.snapshot()
        self.assertIn("Nenhuma alteracao", self.run_jls("install", "hello", "--dry-run"))
        self.assertEqual(before, self.snapshot())
        self.assertFalse((self.work / "cache").exists())
        self.assertIn("cancelada", self.run_jls("install", "hello", answer="n\n"))
        self.assertEqual(before, self.snapshot())
        self.assertEqual(self.snapshot(), self.initial)

    def test_confirmation_yes_persistence_and_external_import(self):
        self.run_jls("install", "hello", answer="sim\n")
        manifest = json.loads((self.project / "jls.json").read_text())
        lock = json.loads((self.project / "jls.lock").read_text())
        self.assertEqual(manifest["dependencies"], {"hello": "^1.0.0"})
        self.assertEqual(lock["packages"][0]["version"], "1.0.0")
        self.assertEqual(lock["packages"][0]["dist"]["sha256"], self.entries[0]["dist"]["sha256"])
        script = self.project / "app.jls"
        script.write_text('import hello\nshow(hello.greet("Lucas"))\n', encoding="utf8")
        output = self.run_jls("run", str(script), registry=False, cwd=REPO.parent)
        self.assertIn("Ola, Lucas", output)

    def test_yes_and_repeated_install(self):
        self.run_jls("install", "hello@1.0.0", "-y")
        before = self.snapshot()
        self.assertIn("ja esta instalado", self.run_jls("install", "hello@1.0.0", "--yes"))
        self.assertEqual(before, self.snapshot())

    def test_eof_requires_yes(self):
        self.assertIn("--yes", self.run_jls("install", "hello", ok=False))
        self.assertEqual(self.snapshot(), self.initial)

    def test_confirmation_bilingual_and_uninstall_cancellation(self):
        for answer in ["y", "Y", "yes", "s", "sim", ""]:
            self.run_jls("install", "hello", answer=answer+"\n")
            before=self.snapshot()
            for cancel in ["n", "N", "no", "nao", "não", ""]:
                self.run_jls("uninstall", "hello", answer=cancel+"\n")
                self.assertEqual(before,self.snapshot())
            self.run_jls("uninstall", "hello", "--yes")

    def test_manifest_fields_and_lock_reconciliation(self):
        (self.project/"jls.json").write_text(json.dumps({"nome":"Projeto","principal":"app.jls","custom":{"keep":True}}))
        self.run_jls("install","hello","--yes")
        manifest=json.loads((self.project/"jls.json").read_text())
        self.assertEqual(manifest["custom"],{"keep":True})
        manifest["dependencies"]["hello"]="1.0.0"
        (self.project/"jls.json").write_text(json.dumps(manifest))
        self.run_jls("install","--yes",registry=False)
        self.assertEqual(json.loads((self.project/"jls.lock").read_text())["dependencies"],{"hello":"1.0.0"})

    def test_corrupt_installed_file_requires_force(self):
        self.run_jls("install","hello","--yes")
        (self.project/".jls/packages/hello/main.jls").write_text("corrupt")
        self.assertIn("JL880",self.run_jls("install","hello","--yes",ok=False))
        self.run_jls("install","hello","--force","--yes")
        self.assertIn("greet",(self.project/".jls/packages/hello/main.jls").read_text())

    def test_archive_windows_paths_duplicates_and_links(self):
        for path in ["C:/outside.txt","native/file:ads","NUL.txt","trailing. ","MAIN.jls"]:
            self.entries=[]
            entry=self.package("hello","1.0.0")
            archive=self.registry/"hello-1.0.0.zip"
            with zipfile.ZipFile(archive,"a") as z:z.writestr(path,"unsafe")
            entry["dist"].update(sha256=hashlib.sha256(archive.read_bytes()).hexdigest(),size=archive.stat().st_size)
            self.save()
            self.assertIn("JL878",self.run_jls("install","hello","--yes",ok=False))
            self.assertEqual(self.snapshot(), self.initial)
        self.entries=[]
        entry=self.package("hello","1.0.0")
        archive=self.registry/"hello-1.0.0.zip"
        with zipfile.ZipFile(archive,"a") as z:
            link=zipfile.ZipInfo("linked");link.create_system=3;link.external_attr=0o120777<<16
            z.writestr(link,"../outside")
        entry["dist"].update(sha256=hashlib.sha256(archive.read_bytes()).hexdigest(),size=archive.stat().st_size)
        self.save()
        self.assertIn("JL878",self.run_jls("install","hello","--yes",ok=False))

    def test_update_one_does_not_update_other_roots(self):
        self.package("other","1.0.0");self.save()
        self.run_jls("install","hello","--yes")
        self.run_jls("install","other","--yes")
        self.package("hello","1.1.0");self.package("other","1.1.0");self.save()
        self.run_jls("update","hello","--yes")
        packages=json.loads((self.project/"jls.lock").read_text())["packages"]
        self.assertEqual({p["name"]:p["version"] for p in packages},{"hello":"1.1.0","other":"1.0.0"})

    def test_repl_and_legacy_lib_share_manager(self):
        command=f'lib install hello --registry "{self.index}" --yes\nlist\n.exit\n'
        output=self.run_jls("repl",answer=command,registry=False)
        self.assertIn("substituido",output)
        self.assertIn("hello@1.0.0",output)
        self.assertTrue((self.project/".jls/packages/hello/main.jls").exists())

    def test_transaction_recovery_preserves_originals(self):
        self.run_jls("install","hello","--yes")
        before=self.snapshot()
        transaction=self.project/".jls/transaction"
        (transaction/"backup").mkdir(parents=True)
        for name in ["jls.json","jls.lock"]:
            (transaction/"backup"/name).write_bytes((self.project/name).read_bytes())
            (self.project/name).write_text("interrupted")
        (self.project/".jls/packages").rename(transaction/"backup/packages")
        (self.project/".jls/packages").mkdir()
        (transaction/"owner").write_text(str(self.project.resolve()),encoding="utf8")
        (transaction/"state.json").write_text(json.dumps(dict(phase="committing",hadPackages=True)))
        self.run_jls("install","--yes",registry=False)
        self.assertEqual(before,self.snapshot())

    def test_unowned_transaction_never_deleted(self):
        transaction=self.project/".jls/transaction"
        transaction.mkdir(parents=True)
        (transaction/"user-file.txt").write_text("keep")
        before=self.snapshot()
        self.run_jls("install","--yes",registry=False,ok=False)
        self.assertEqual(before,self.snapshot())

    def test_missing_package_and_version(self):
        self.assertIn("JL870", self.run_jls("install", "missing", "--yes", ok=False))
        self.assertIn("JL871", self.run_jls("install", "hello@9.0.0", "--yes", ok=False))
        self.assertEqual(self.snapshot(), self.initial)

    def test_incompatible_runtime_and_platform(self):
        self.entries[0]["jlsVersion"] = ">=99.0.0"
        self.save()
        self.assertIn("JL871", self.run_jls("install", "hello", "--yes", ok=False))
        self.entries[0]["jlsVersion"] = ">=3.2.0"
        self.entries[0]["platforms"] = ["unavailable"]
        self.save()
        self.assertIn("JL876", self.run_jls("install", "hello", "--yes", ok=False))

    def test_hash_failure_rolls_back_existing_project(self):
        self.run_jls("install", "hello", "--yes")
        bad = self.package("broken", "1.0.0")
        bad["dist"]["sha256"] = "0" * 64
        self.save()
        before = self.snapshot()
        self.assertIn("JL873", self.run_jls("install", "broken", "--yes", ok=False))
        self.assertEqual(before, self.snapshot())
        self.assertFalse((self.project / ".jls/transaction").exists())

    def test_dependencies_order_cycle_and_conflict(self):
        self.package("base", "1.0.0")
        self.package("feature", "1.0.0", dependencies={"base": "^1.0.0"})
        self.save()
        self.run_jls("install", "feature", "--yes")
        locked = json.loads((self.project / "jls.lock").read_text())["packages"]
        self.assertEqual([p["name"] for p in locked], ["base", "feature"])
        self.package("cyclea", "1.0.0", dependencies={"cycleb": "1.0.0"})
        self.package("cycleb", "1.0.0", dependencies={"cyclea": "1.0.0"})
        self.package("conflict", "1.0.0", dependencies={"base": "^2.0.0"})
        self.save()
        before = self.snapshot()
        self.assertIn("JL875", self.run_jls("install", "cyclea", "--yes", ok=False))
        self.run_jls("install", "conflict", "--yes", ok=False)
        self.assertEqual(before, self.snapshot())

    def test_uninstall_default_no_and_yes(self):
        self.run_jls("install", "hello", "--yes")
        before = self.snapshot()
        self.run_jls("uninstall", "hello", answer="\n")
        self.assertEqual(before, self.snapshot())
        self.run_jls("uninstall", "hello", "--yes")
        self.assertFalse((self.project / ".jls/packages/hello").exists())
        self.assertEqual(json.loads((self.project / "jls.lock").read_text())["packages"], [])

    def test_lock_offline_restore_cache(self):
        self.run_jls("install", "hello", "--yes")
        package_dir = self.project / ".jls/packages/hello"
        for p in package_dir.iterdir():
            p.unlink()
        package_dir.rmdir()
        # No registry/archive remains available; lock+verified global cache restore.
        for p in self.registry.iterdir():
            p.unlink()
        self.run_jls("install", "--yes", registry=False)
        self.assertTrue((package_dir / "main.jls").is_file())

    def test_update_search_info_list(self):
        self.run_jls("install", "hello", "--yes")
        self.package("hello", "1.1.0", code='func greet(name) { return "Novo, " + name }\n')
        self.save()
        self.assertIn("hello", self.run_jls("search", "hell"))
        self.assertIn("1.1.0", self.run_jls("info", "hello"))
        self.run_jls("update", "hello", "--yes")
        self.assertIn("hello@1.1.0", self.run_jls("list", registry=False))

    def test_official_modules_protected(self):
        self.assertIn("biblioteca oficial", self.run_jls("install", "database", "--yes"))
        self.assertEqual(self.snapshot(), self.initial)
        self.package("json", "1.0.0")
        self.save()
        self.run_jls("install", "json", "--yes")
        self.assertEqual(self.snapshot(), self.initial)
        self.assertIn("JL872", self.run_jls("install", "hello", "--yes", ok=False))

    def test_tampering_and_traversal(self):
        archive = self.registry / "hello-1.0.0.zip"
        with zipfile.ZipFile(archive, "a") as z:
            z.writestr("../outside.txt", "forbidden")
        self.entries[0]["dist"].update(sha256=hashlib.sha256(archive.read_bytes()).hexdigest(), size=archive.stat().st_size)
        self.save()
        self.assertIn("JL878", self.run_jls("install", "hello", "--yes", ok=False))
        self.assertEqual(self.snapshot(), self.initial)
        self.assertFalse((self.work / "outside.txt").exists())

    def test_provider_missing_and_sqlite_real(self):
        script = self.project / "sqlite.jls"
        script.write_text('import [#database]\nlet db = database.connect("sqlite://real.db")\n'
                          'db.execute("CREATE TABLE users (name TEXT)")\n'
                          'db.execute("INSERT INTO users VALUES (?)", ["Lucas"])\n'
                          'db.begin()\ndb.execute("INSERT INTO users VALUES (?)", ["Cancelado"])\n'
                          'db.rollback()\nshow(db.queryOne("SELECT name FROM users").name)\n'
                          'show(db.query("SELECT * FROM users").tamanho())\nshow(db.driver)\ndb.close()\n', encoding="utf8")
        output = self.run_jls("run", str(script), registry=False)
        self.assertIn("Lucas", output)
        self.assertIn("sqlite", output)
        self.assertTrue((self.project / "real.db").read_bytes().startswith(b"SQLite format 3"))
        script.write_text('import #database\nlet db = database.connect("postgresql://localhost/test")\n')
        self.assertIn("jls install postgresql", self.run_jls("run", str(script), registry=False, ok=False))


if __name__ == "__main__":
    unittest.main(verbosity=2)
