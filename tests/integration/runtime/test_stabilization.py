"""Local stabilization contracts: real runtime/stdin, no external services."""
import datetime
import json
import os
import re
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get("JLS_TEST_EXE", ROOT / "build/jls.exe"))


class Stabilization(unittest.TestCase):
    def execute(self, source, input="", ok=True):
        with tempfile.TemporaryDirectory(prefix="jls-stabilization-") as directory:
            script = Path(directory) / "case.jls"
            script.write_text(source, encoding="utf8")
            result = subprocess.run([str(EXE), "--no-color", "run", str(script)], input=input.encode("utf8"),
                cwd=directory, capture_output=True, timeout=30,
                env=os.environ | {"JLS_NO_UPDATE_CHECK": "1"})
            output = (result.stdout + result.stderr).decode("utf8").replace("\r\n", "\n")
            self.assertEqual(result.returncode, 0 if ok else 1, output)
            return output

    def test_chat_password_correct_and_incorrect(self):
        code = '''va senha="12345"
va input=chat("Digite a senha: ")
se (input == senha) { mostrar("certa") } senao { mostrar("errada") }'''
        for answer, expected in (("12345\n", "certa"), ("999\n", "errada")):
            with self.subTest(answer=answer):
                self.assertEqual(self.execute(code, answer).strip(), "Digite a senha: " + expected)

    def test_chat_is_immediate_string_and_preserves_spaces(self):
        code = 'va value=chat("Nome: ")\nmostrar(value == " Lucas ")\nmostrar("[" + value + "]")'
        self.assertEqual(self.execute(code, " Lucas \r\n").splitlines(), ["Nome: true", "[ Lucas ]"])

    def test_chat_and_ler_read_one_line_each(self):
        code = 'va first=chat("A:")\nva second=ler("B:")\nmostrar(first)\nmostrar(second)'
        self.assertEqual(self.execute(code, "one\ntwo\n").splitlines(), ["A:B:one", "two"])

    def test_chat_reads_even_when_value_is_not_printed(self):
        self.assertEqual(self.execute('va value=chat("INPUT:")\nmostrar("AFTER")', "answer\n").strip(), "INPUT:AFTER")
        self.assertIn("InputError", self.execute('va value=chat("INPUT:")\nmostrar("AFTER")', ok=False))

    def test_chat_eof_is_controlled(self):
        result = self.execute('va value=chat("Nome: ")', ok=False)
        self.assertIn("InputError", result)
        self.assertNotIn("JL010", result)

    def test_if_independent_from_input(self):
        self.assertEqual(self.execute('va senha="12345"\nva input="12345"\nse(input==senha){mostrar("certa")}senao{mostrar("errada")}').strip(), "certa")
        self.assertEqual(self.execute('va senha="12345"\nva input="999"\nse(input==senha){mostrar("certa")}senao{mostrar("errada")}').strip(), "errada")
        self.assertEqual(self.execute('va ativo=true\nse(ativo){mostrar("ativo")}senao{mostrar("inativo")}\nva idade=20\nse(idade>=18){mostrar("maior")}senao{mostrar("menor")}\nfunc valido(){retorne true}\nse(valido()){mostrar("ok")}').splitlines(), ["ativo", "maior", "ok"])

    def test_generic_and_native_returns_are_values(self):
        self.assertEqual(self.execute('func valor(){retorne 42}\nva result=valor()\nmostrar(result)\nva text=str(12)\nmostrar(text == "12")').splitlines(), ["42", "true"])

    def test_math_required_variable_returns(self):
        source = '''import #calc como math
va a=math.raiz(81)
va b=math.media([5,10,15,20])
va c=math.produtoEscalar([1,2,3],[4,5,6])
va d=math.determinante([[1,2],[3,4]])
va pi=math.PI
mostrar(a)
mostrar(b)
mostrar(c)
mostrar(d)
mostrar(pi)'''
        lines = self.execute(source).splitlines()
        self.assertEqual(lines[:4], ["9", "12.5", "32", "-2"])
        self.assertAlmostEqual(float(lines[4]), 3.141592653589793, places=13)

    def test_all_math_methods_direct_and_stored_with_existing_aliases(self):
        cases = {
            "subtrair":"[5,4],[2,1]", "multiplicar":"[[1,2],[3,4]],[[1,0],[0,1]]",
            "dividir":"6,2", "resto":"7,2", "potencia":"2,3", "raiz":"81", "raizCubica":"27", "absoluto":"-3", "arredondar":"2.5",
            "teto":"2.1", "piso":"2.9", "truncar":"-2.9", "seno":"0", "cosseno":"0",
            "tangente":"0", "aseno":"0", "acosseno":"1", "atangente":"1", "log":"1",
            "log10":"100", "exp":"1", "media":"[1,2,3]", "mediana":"[1,2,3]",
            "moda":"[1,2,2]", "maximo":"[1,2,3]", "minimo":"[1,2,3]",
            "variancia":"[1,2,3]", "desvioPadrao":"[1,2,3]", "somaLista":"[1,2,3]",
            "produtoLista":"[1,2,3]", "vetor":"1,2,3", "formatar":"[1,2,3]",
            "normalizar":"[3,4]", "somar":"[1,2],[3,4]", "produtoEscalar":"[1,2,3],[4,5,6]",
            "produtoVetorial":"[1,0,0],[0,1,0]", "distancia":"[1,2],[3,4]",
            "matriz":"[[1,2],[3,4]]", "transposta":"[[1,2],[3,4]]",
            "determinante":"[[1,2],[3,4]]", "identidade":"2", "inversa":"[[4,7],[2,6]]",
            "inteiro":"4,4", "decimal":"2.5,2.5", "radianos":"180", "graus":"3.141592653589793",
        }
        source=(ROOT/'src/runtime/math/native_math.cpp').read_text(encoding='utf8')
        native=set(re.findall(r'math->definirNativo\("([^"]+)"',source))
        self.assertEqual(native,set(cases)|{'aleatorio','booleano','exibir'})
        aliases=dict(re.findall(r'\{"([^"]+)",\s*"([^"]+)"\}',source.split('for (const auto &[alias, original]')[-1]))
        calls=dict(cases)
        calls.update({alias:cases[name] for alias,name in aliases.items() if name in cases})
        for name,args in calls.items():
            with self.subTest(method=name):
                text=self.execute(f'import #calc como math\nmostrar(math.{name}({args}))\nmostrar("__SPLIT__")\nva result=math.{name}({args})\nmostrar(result)')
                direct,stored=text.split('__SPLIT__\n')
                self.assertEqual(direct,stored)
                self.assertTrue(direct.strip())
        for name in ('PI','E'):
            output=self.execute(f'import #calc como math\nmostrar(math.{name})\nva value=math.{name}\nmostrar(value)').splitlines()
            self.assertEqual(output[0],output[1])
        for name in ('aleatorio','random'):
            output=self.execute(f'import #calc como math\nmostrar(math.{name}())\nva value=math.{name}()\nmostrar(value)').splitlines()
            self.assertTrue(all(0<=float(value)<1 for value in output))
        for name in ('booleano','boolean'):
            output=self.execute(f'import #calc como math\nmostrar(math.{name}())\nva value=math.{name}()\nmostrar(value)').splitlines()
            self.assertTrue(all(value in ('true','false') for value in output))
        for name in ('exibir','display'):
            output=self.execute(f'import #calc como math\nmostrar(math.{name}([1,2]))\nmostrar("__SPLIT__")\nva value=math.{name}([1,2])\nmostrar(value)')
            direct,stored=output.split('__SPLIT__\n');self.assertEqual(direct,stored)
        evidence=ROOT/'artifacts/stabilization/math-return-contracts.json'
        evidence.parent.mkdir(parents=True,exist_ok=True)
        evidence.write_text(json.dumps({'canonicalMethods':len(native),'deterministicNames':len(calls),'constants':2,
            'randomNames':4,'proceduralNames':2,'directAndStored':True},indent=2),encoding='utf8')

    def test_math_subtract_signature(self):
        self.assertEqual(self.execute('import #calc como math\nva value=math.subtrair(10,2)\nmostrar(value)\nmostrar(math.subtract(10,2))').splitlines(),['8','8'])
        self.assertIn('JL013',self.execute('import #calc como math\nmath.subtrair(10 - 2)',ok=False))

    def test_math_invalid_arguments_are_not_internal_errors(self):
        cases = {
            'math.media("x")': 'JL004',
            'math.subtrair("x", 2)': 'JL004',
            'math.media([])': 'JL013',
            'math.raiz(-1)': 'JL013',
            'math.somar([1], [1,2])': 'JL013',
            'math.matriz([[1], [1,2]])': 'JL013',
            'math.inversa([[1,2],[2,4]])': 'JL013',
            'math.identidade(1.5)': 'JL013',
            'math.identidade(1025)': 'JL013',
            'math.inteiro(3, 1)': 'JL013',
            'math.aleatorio(1)': 'JL013',
            'math.booleano(1)': 'JL013',
        }
        for expression, diagnostic in cases.items():
            with self.subTest(expression=expression):
                output = self.execute('import #calc como math\n' + expression, ok=False)
                self.assertIn(diagnostic, output)
                self.assertNotIn('JL010', output)

    def test_time_hour_selector_and_existing_alias(self):
        before = datetime.datetime.now().hour
        output = self.execute('va full=tempo.agora()\nva hour=tempo.agora(hr)\nva english=time.now(hr)\nmostrar(full.hora)\nmostrar(hour)\nmostrar(english)').splitlines()
        after = datetime.datetime.now().hour
        self.assertTrue(all(float(x).is_integer() and 0 <= int(x) <= 23 for x in output))
        self.assertTrue(all(int(x) in (before, after) for x in output))
        self.assertIn("JL013", self.execute('tempo.agora("hr")', ok=False))
        self.assertIn("JL013", self.execute('tempo.agora(1)', ok=False))

    def test_removed_image_module_is_rejected(self):
        output = self.execute("import #image", ok=False)
        self.assertIn("JL002", output)
        self.assertNotIn("JL010", output)

    def test_official_audio_module_is_available(self):
        source = "import #audio\nmostrar(audio.sine(440, 0.1, 8000).sampleRate)"
        self.assertEqual(self.execute(source).strip(), "8000")

    def test_whatsapp_link_positional_unicode(self):
        source = 'import #whatsapp\nmostrar(whatsapp.link("+55 (11) 99999-9999"))\nmostrar(whatsapp.link("+55 (11) 99999-9999", "Olá, Lucas! 🚀"))'
        self.assertEqual(self.execute(source).splitlines(), ["https://wa.me/5511999999999", "https://wa.me/5511999999999?text=Ol%C3%A1%2C%20Lucas!%20%F0%9F%9A%80"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
