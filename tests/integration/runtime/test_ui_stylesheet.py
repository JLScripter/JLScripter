"""Real parser/interpreter invocations; GUI behavior is verified separately on Win32."""
import os
from pathlib import Path
import subprocess
import unittest
import uuid

ROOT = Path(__file__).resolve().parents[3]
JLS = Path(os.environ.get("JLS_EXECUTABLE", ROOT / "build/jls.exe"))

class Stylesheet(unittest.TestCase):
    def setUp(self):
        self.work = ROOT / "artifacts/ui-stylesheet" / uuid.uuid4().hex
        self.work.mkdir(parents=True)
        self.env = os.environ | {"JLS_NO_UPDATE_CHECK": "1", "JLS_CONFIG_PATH": str(self.work / "config")}

    def run_source(self, source, expected=None):
        path = self.work / "program.jls"
        path.write_text(source, encoding="utf8")
        result = subprocess.run([str(JLS), "--no-color", "run", str(path)],
                                cwd=ROOT, env=self.env, text=True, encoding="utf8",
                                capture_output=True, timeout=15)
        output = result.stdout + result.stderr
        (self.work / "output.txt").write_text(output, encoding="utf8")
        if expected:
            self.assertNotEqual(result.returncode, 0, output)
            self.assertIn(expected, " ".join(output.replace("|", " ").split()))
        else:
            self.assertEqual(result.returncode, 0, output)
            self.assertIn("UI_TEST_OK", output)
        return output

    def test_new_syntax_elements_aliases_units_and_sheets(self):
        self.run_source('''import [#ui, #style]
va app = ui.janela()
func clicked(evento) { mostrar("SHOULD_NOT_RUN") }
app.ui({
 main(classe="a b", id="main") {
  h1(classe="titulo") = "Titulo"
  h2 = "Segundo"
  p = "Texto"
  button(clique=clicked, desabilitado=false) = "Salvar"
  picture { source(fonte="a.png") img(fonte="b.png", alternativo="Logo", largura=100) }
  audio(controles=true) { source(src="audio.mp3", type="audio/mpeg") }
  video(src="v.mp4") { track(src="v.vtt") }
  canvas(id="canvas", width=800, height=600)
  input(tipo="senha", id="senha", obrigatorio)
  datalist(id="cidades") { option(valor="Goiania") }
  select { option(valor="go", selecionado=true) = "Goias" }
  table { thead { tr { th = "Nome" } } tbody { tr { td = "Lucas" } } }
  dl { dt = "Termo" dd = "Descricao" }
  menu { li = "Item" }
  abbr = "JLS"
  time = "12:00"
  var = "x"
  wbr
 }
})
app.style({
 main { width = 100%; height = 100% }
 .a { color = "white" }
 .b { padding = 10pt }
 #main { fontSize = 2rem }
 button { hover { scale = 1.02 } disabled { opacity = 0.5 } }
})
va previous = style({width: 30px, color("red")})
va theme = style.tema({primaria = "#ff3030"})
mostrar(12pt)
mostrar(2vmin)
mostrar(90deg)
mostrar("UI_TEST_OK")
''')

    def test_hyphenated_class_and_id_selectors_are_contextual(self):
        self.run_source('''import #ui
va app = ui.window()
app.style({
 .card-purple { color = "white" }
 .sidebar-item { padding = 4px }
 #chat-input { margin = 2px }
 #send-button { borderRadius = 3px }
})
mostrar("UI_TEST_OK")''')

    def test_hyphenated_selectors_do_not_change_subtraction(self):
        output = self.run_source('''va resultado = 10-5
va a = 11
va b = 4
va diferenca = a-b
mostrar(resultado)
mostrar(diferenca)
mostrar("UI_TEST_OK")''')
        self.assertIn("5", output)
        self.assertIn("7", output)

    def test_selector_diagnostic_has_location_and_context(self):
        output = self.run_source('import #ui\nva app = ui.window()\napp.style({ .card-purple color = "white" })', "UIStyleSelectorError")
        normalized = " ".join(output.replace("|", " ").split())
        for detail in ["Arquivo:", "Linha:", "Coluna:", "Trecho:", "Esperado:", "Recebido:", "Explicacao:", "Sugestao:", ".card-purple"]:
            self.assertIn(detail, normalized)

    def test_handlers_are_not_executed_on_construction(self):
        output = self.run_source('''import #ui
func fail() { mostrar("BAD_HANDLER_EXECUTION") }
va app = ui.window()
app.ui({button(click=fail) = "Ready"})
mostrar("UI_TEST_OK")''')
        self.assertNotIn("BAD_HANDLER_EXECUTION", output)

    def test_ids_duplicate_across_tree(self):
        self.run_source('import #ui\nva a=ui.window()\na.ui({main { h1(id="x")="A" p(id="x")="B" }})', "UIIdError")
        self.run_source('import #ui\nva a=ui.window()\na.ui({main {button {text(id="x")="A"} p(id="x")="B" }})', "UIIdError")

    def test_unknown_attribute_and_alias_duplicates(self):
        self.run_source('import #ui\nva a=ui.window()\na.ui({h1(placeholder="wrong")="A"})', "UIAttributeError")
        self.run_source('import #ui\nva a=ui.window()\na.ui({h1(class="a",classe="b")="A"})', "atributo duplicado")
        self.run_source('import #ui\nva a=ui.window()\na.ui({buton="A"})', "Voce quis dizer 'button'")

    def test_void_and_hierarchy(self):
        for ui in ['img(src="x") { text="wrong" }', 'table { p="wrong" }', 'picture { button="wrong" }', 'datalist { h1="wrong" }', 'ul { div {} }']:
            self.run_source('import #ui\nva a=ui.window()\na.ui({' + ui + '})', "UIElementError")

    def test_invalid_selector_and_values(self):
        self.run_source('import #ui\nva a=ui.window()\na.style({ . { color="red" } })', "UIStyleSelectorError")
        self.run_source('import #ui\nva a=ui.window()\na.style({ h1 { fontSize="wrong" } })', "StyleValueError")
        self.run_source('import #ui\nva a=ui.window()\na.style({ h1 { largurra=2px } })', "StylePropertyError")

    def test_unsupported_renderer_is_explicit(self):
        for ui in ['audio(src="x.mp3")', 'video(src="x.mp4")', 'canvas(width=100,height=100)', 'iframe(src="https://example.invalid")']:
            self.run_source('import #ui\nva a=ui.window()\na.ui({' + ui + '})\na.open()', "nao suportado neste renderer")

    def test_known_css_model_has_no_fake_native_effect(self):
        for declaration in ['backdropFilter="blur(5px)"', 'hover { backdropFilter="blur(5px)" }',
                            'rotation=10deg', 'focus { transition={duration:100 ms} }']:
            self.run_source('''import #ui
va a=ui.window()
a.ui({ button="CSS" })
a.style({ button { ''' + declaration + ''' } })
a.open()''', "nao suportada neste renderer")

    def test_image_dimensions_reject_angles_and_negative_values(self):
        for dimension in ['-1px', '30deg', '-10', '2turn']:
            self.run_source('import #ui\nva a=ui.window()\na.ui({img(src="missing.png",width=' + dimension + ')})', "UIAttributeError")

    def test_native_rejects_unimplemented_layout_and_rich_children(self):
        self.run_source('import #ui\nva a=ui.window()\na.ui({button="X"})\na.style({button {display="grid"}})\na.open()', "nao suportado neste renderer")
        self.run_source('import #ui\nva a=ui.window()\na.ui({p {strong="X"}})\na.open()', "nao suportado neste renderer")
        self.run_source('import #ui\nva a=ui.window()\na.ui({select {option(disabled)="X"}})\na.open()', "nao suportado neste renderer")

if __name__ == "__main__":
    unittest.main()
