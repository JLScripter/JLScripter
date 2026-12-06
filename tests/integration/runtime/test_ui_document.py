"""Runtime/packaging tests. Native menu interaction is a separate visual check."""
import os
from pathlib import Path
import subprocess
import unittest
import uuid

ROOT = Path(__file__).resolve().parents[3]
JLS = Path(os.environ.get("JLS_EXECUTABLE", ROOT / "build/jls.exe"))


class DocumentRuntime(unittest.TestCase):
    def setUp(self):
        self.work = ROOT / "artifacts/ui-document" / uuid.uuid4().hex
        self.work.mkdir(parents=True)
        self.env = os.environ | {"JLS_NO_UPDATE_CHECK": "1", "JLS_CONFIG_PATH": str(self.work / "config")}

    def run_process(self, args, expected=0, executable=JLS):
        result = subprocess.run([str(executable), "--no-color", *args] if executable == JLS else [str(executable)],
                                cwd=self.work, env=self.env, text=True, encoding="utf8",
                                capture_output=True, timeout=45)
        self.assertEqual(result.returncode, expected, result.stdout + result.stderr)
        return result.stdout + result.stderr

    def test_run_development_bilingual(self):
        source = self.work / "app.jls"
        source.write_text('import #ui\nva app=ui.window()\nmostrar(app.info().development)\nmostrar(app.informacoes().desenvolvimento)', encoding="utf8")
        output = self.run_process(["run", str(source)])
        self.assertEqual(output.split(), ["true", "true"])

    def test_explicit_and_automatic_body_syntax(self):
        source = self.work / "app.jls"
        source.write_text('''import [#ui, #style]
va a=ui.window()
a.ui({h1="Auto"})
a.style({ body { margin=0px; padding=24px; width=100%; height=100% } })
va b=ui.janela()
b.ui({body(id="app",class="pagina") {h1="Explicit"}})
b.style({ body { margem=8px } #app { padding=16px; modeloCaixa="caixa-borda" } })
mostrar("DOCUMENT_SYNTAX_OK")''', encoding="utf8")
        self.assertIn("DOCUMENT_SYNTAX_OK", self.run_process(["run", str(source)]))

    def test_nested_body_is_not_silently_injected_or_rendered(self):
        source = self.work / "app.jls"
        source.write_text('import #ui\nva app=ui.window()\napp.ui({body {body {h1="Wrong"}}})\napp.open()', encoding="utf8")
        output = self.run_process(["run", str(source)], expected=1)
        self.assertIn("UIElementError", output)

    def test_preview_panel_example_constructs_in_real_runtime(self):
        # Exercise the real example's parser, handlers and stylesheet without
        # opening another native window in this non-interactive test suite.
        source = self.work / "panel.jls"
        example = (ROOT / "examples/ui/ui_preview_panel.jls").read_text(encoding="utf8")
        self.assertEqual(example.count("app.abrir()"), 1)
        source.write_text(example.replace("app.abrir()", 'mostrar("PREVIEW_PANEL_MODEL_OK")'), encoding="utf8")
        self.assertIn("PREVIEW_PANEL_MODEL_OK", self.run_process(["run", str(source)]))

    def test_real_release_and_debug_packages_read_mode(self):
        (self.work / "jls.project").write_text('name=ViewportPackage\nentry=app.jls\ntarget=windows\n', encoding="utf8")
        (self.work / "jls.json").write_text('{"name":"viewport-package","version":"1.0.0","dependencies":{}}', encoding="utf8")
        (self.work / "app.jls").write_text('import #ui\nva app=ui.window()\nmostrar(app.info().development)', encoding="utf8")
        for mode, expected in [("release", "false"), ("debug", "true")]:
            self.run_process(["build", "--target", "windows", "--" + mode])
            folder = self.work / "dist/windows/ViewportPackage"
            self.assertIn("mode=" + mode, (folder / "jls.app").read_text(encoding="utf8"))
            output = self.run_process([], executable=folder / "ViewportPackage.exe")
            self.assertEqual(output.strip(), expected)


if __name__ == "__main__":
    unittest.main()
