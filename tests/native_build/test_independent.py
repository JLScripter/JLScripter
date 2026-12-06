"""Real Windows JLShell build with the C++ graph in an isolated checkout."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
JLS = Path(sys.argv.pop(1)).resolve()


@unittest.skipUnless(os.name == "nt", "native UCRT64 recipe")
class IndependentBuild(unittest.TestCase):
    def test_clean_incremental_and_recovery(self):
        compiler = shutil.which("g++")
        toolchain = os.environ.get("JLS_NATIVE_TOOLCHAIN") or (
            str(Path(compiler).parent) if compiler else ""
        )
        self.assertTrue(toolchain, "Install MSYS2 UCRT64 or set JLS_NATIVE_TOOLCHAIN")
        env = dict(os.environ, JLS_NATIVE_TOOLCHAIN=toolchain, JLS_NO_UPDATE_CHECK="1")
        env["PATH"] = os.pathsep.join(
            (str(Path(os.environ["SystemRoot"]) / "System32"), os.environ["SystemRoot"])
        )

        def run(args, cwd, expected=0):
            result = subprocess.run(
                list(map(str, args)), cwd=cwd, env=env, text=True,
                encoding="utf-8", errors="replace", capture_output=True, timeout=420
            )
            output = result.stdout + result.stderr
            self.assertEqual(result.returncode, expected, output)
            return output

        with tempfile.TemporaryDirectory(prefix="JLS independent ") as tmp:
            project = Path(tmp)
            shutil.copytree(ROOT / "src", project / "src")
            for relative in (
                "installer/version.json",
                "installer/icons/jlscript.ico",
                "installer/windows/jlshell-version.rc.in",
            ):
                target = project / relative
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(ROOT / relative, target)
            self.assertFalse((project / "jls-native-build.plan").exists())
            command = [
                JLS, "--no-color", "run", "build", "--strict",
                "--target", "jlshell", "--parallel", "2",
            ]
            out = project / "build-native/release/jlshell.exe"
            first = run(command, project)
            self.assertIn("Processos: 2", first)
            self.assertIn("[OK] 19 executadas", first)
            self.assertIn("JLShell", run([out, "--version"], project))
            self.assertIn("[OK] 0 executadas", run(command, project))

            manifest = project / "src/tooling/build/jlshell-sources.txt"
            old_manifest = manifest.read_text()
            source = project / "src/build_probe.cpp"
            header = project / "src/build_probe.hpp"
            header.write_text("inline constexpr int buildProbeValue = 1;\n")
            source.write_text('#include "build_probe.hpp"\nint buildProbe() { return buildProbeValue; }\n')
            manifest.write_text(old_manifest + "src/build_probe.cpp\n")
            self.assertIn("[OK]", run(command, project))
            # The first addition can invalidate broader header-name signatures.
            self.assertIn("[OK] 0 executadas", run(command, project))
            header.write_text("inline constexpr int buildProbeValue = 2;\n")
            self.assertIn("[OK] 2 executadas", run(command, project))

            before = hashlib.sha256(out.read_bytes()).hexdigest()
            source.write_text("int buildProbe() { return doesNotCompile; }\n")
            self.assertIn("doesNotCompile", run(command, project, expected=1))
            self.assertEqual(hashlib.sha256(out.read_bytes()).hexdigest(), before)
            source.unlink()
            manifest.write_text(old_manifest)
            self.assertIn("[OK] 1 executadas", run(command, project))
            self.assertIn("[OK] 0 executadas", run(command, project))

            program = project / "build_api.jls"
            program.write_text(
                'import #build\n'
                'va p = build.detect("./")\n'
                'p.configure({target: "jlshell", parallel: 2})\n'
                'p.on("progress", func(evento) {\n'
                '    if (evento.percentage == 100) { mostrar("BUILD_EVENT_OK") }\n'
                '})\n'
                'va r = p.compile()\n'
                'if (r.success) { mostrar("BUILD_API_OK") }\n'
            )
            api = run([JLS, "--no-color", "run", program], project)
            self.assertIn("BUILD_EVENT_OK", api)
            self.assertIn("BUILD_API_OK", api)

            unknown = project / "unrecognized"
            unknown.mkdir()
            self.assertIn("Nenhum projeto", run([JLS, "run", "build"], unknown))
            self.assertEqual(list(unknown.iterdir()), [])


if __name__ == "__main__":
    unittest.main()
