"""Source audit regressions: real interpreter, physical local files, no network."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get("JLS_TEST_EXE", ROOT / "build/jls.exe"))


class SourceRegressions(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix="jls-src-audit-")
        self.addCleanup(self.directory.cleanup)
        self.work = Path(self.directory.name)

    def execute(self, code, *, ok=True, command="run"):
        path = self.work / "case.jls"
        path.write_text(code, encoding="utf8")
        result = subprocess.run(
            [str(EXE), "--no-color", command, str(path)], cwd=self.work,
            env=os.environ | {"JLS_NO_UPDATE_CHECK": "1", "JLS_CONFIG_PATH": str(self.work / "config")},
            capture_output=True, text=True, encoding="utf8", timeout=20,
        )
        self.assertEqual(result.returncode, 0 if ok else 1, result.stdout + result.stderr)
        if not ok:
            self.assertNotIn("JL010", result.stdout + result.stderr)
        return result.stdout if ok else result.stdout + result.stderr

    def test_logical_short_circuit_skips_errors_and_side_effects(self):
        output = self.execute('''va calls = 0
func touch() { calls = calls + 1; return true }
mostrar(false && (1 / 0))
mostrar(true || (1 / 0))
mostrar(false && touch())
mostrar(true || touch())
mostrar(calls)
mostrar(true && touch())
mostrar(false || touch())
mostrar(calls)
''')
        self.assertEqual(output.splitlines(), ["false", "true", "false", "true", "0", "true", "true", "2"])

    def test_increment_decrement_require_numbers(self):
        for value in ('"abc"', "true", "null", "[]", "{}"):
            for operation in ("++", "--"):
                with self.subTest(value=value, operation=operation):
                    self.assertIn("JL004", self.execute(f"va n={value}\nn{operation}", ok=False))
        self.assertEqual(self.execute("va n=2\nn++\nn--\nmostrar(n)").strip(), "2")

    def test_integer_conversion_does_not_overflow_or_ignore_suffixes(self):
        self.assertEqual(self.execute('mostrar(int(2147483648))\nmostrar(int(-12.9))\nmostrar(int(" +42 "))').splitlines(), ["2147483648", "-12", "42"])
        for expression in ('int("12abc")', 'int("12.3")', 'int("9999999999999999999999")', 'int(99999999999999999999)'):
            with self.subTest(expression=expression):
                self.execute("mostrar(" + expression + ")", ok=False)

    def test_decimal_conversion_requires_entire_finite_string(self):
        self.assertEqual(self.execute('mostrar(float(" +12.5 "))').strip(), "12.5")
        for value in ("12abc", "nan", "inf", "1e9999", ""):
            with self.subTest(value=value):
                self.execute("mostrar(float(" + json.dumps(value) + "))", ok=False)

    def test_scientific_notation_preserves_exponent(self):
        output = self.execute('mostrar(float("1.2e30"))\nmostrar(float("1.25e-30"))\nmostrar(float("-1.5e40"))')
        self.assertEqual([float(line) for line in output.splitlines()], [1.2e30, 1.25e-30, -1.5e40])

    def test_numeric_literal_overflow_has_a_language_diagnostic(self):
        output = self.execute("mostrar(" + "9" * 400 + ")", ok=False)
        self.assertIn("JL003", output)

    def test_unary_and_assignment_depth_fail_without_crashing(self):
        self.assertEqual(self.execute("mostrar(" + "(" * 128 + "1" + ")" * 128 + ")").strip(), "1")
        self.assertEqual(self.execute("{" * 100 + "mostrar(1)" + "}" * 100).strip(), "1")
        for source in ("mostrar(" + "!" * 2000 + "true)", "va a=0\n" + "a=" * 2000 + "1",
                       "mostrar(" + "(" * 600 + "1" + ")" * 600 + ")",
                       "{" * 600 + "mostrar(1)" + "}" * 600,
                       "if (true) " * 600 + "mostrar(1)",
                       "func f(){" * 600 + "mostrar(1)" + "}" * 600):
            with self.subTest(prefix=source[:25]):
                self.assertIn("JL003", self.execute(source, ok=False))
                self.assertIn("JL003", self.execute(source, ok=False, command="lint"))

    def test_xml_numeric_entities_require_exact_xml_digits(self):
        self.assertIn('"r":"AA', self.execute('import #xml\nmostrar(xml.parse("<r>&#65;&#x41;&#x1F600;</r>"))'))
        for entity in ("&#65junk;", "&#+65;", "&# 65;", "&#x41z;", "&#x;", "&#0;", "&#xD800;", "&#1114112;"):
            with self.subTest(entity=entity):
                self.execute("import #xml\nxml.parse(" + json.dumps("<r>" + entity + "</r>") + ")", ok=False)

    def test_xml_cdata_is_literal_and_entities_decode_once(self):
        source = '<r><![CDATA[A & B &amp;]]>&amp;lt;</r>'
        output = self.execute("import #xml\nmostrar(xml.parse(" + json.dumps(source) + "))")
        self.assertEqual(json.loads(output), {"r": "A & B &amp;&lt;"})

    def test_xml_rejects_duplicate_attributes_raw_angles_and_excessive_depth(self):
        for xml in ('<r a="1" a="2"/>', '<r a="<"/>', '<r>' * 700 + '</r>' * 700):
            with self.subTest(prefix=xml[:35]):
                self.execute("import #xml\nxml.parse(" + json.dumps(xml) + ")", ok=False)

    def test_csv_empty_quoted_values_and_cr_line_endings(self):
        path = self.work / "dados.csv"
        for contents in (b'value\n""', b'value\r""\r', b'value\r\n""\r\n'):
            path.write_bytes(contents)
            output = self.execute('import #csv\nmostrar(csv.read("dados.csv"))')
            self.assertEqual(json.loads(output), [{"value": ""}])

    def test_csv_multiline_quoted_fields_and_invalid_quotes(self):
        path = self.work / "dados.csv"
        path.write_bytes(b'value,other\r\n"A\r\nB","C""D"\r\n')
        self.assertEqual(json.loads(self.execute('import #csv\nmostrar(csv.ler("dados.csv"))')), [{"value": "A\r\nB", "other": 'C"D'}])
        for contents in (b'value\nabc"def"', b'value\n"abc"def'):
            path.write_bytes(contents)
            self.execute('import #csv\ncsv.read("dados.csv")', ok=False)

    def test_csv_invalid_write_does_not_truncate_existing_file(self):
        path = self.work / "dados.csv"
        path.write_bytes(b"PRESERVE ORIGINAL")
        self.execute('import #csv\ncsv.write("dados.csv", [{name:"ok"}, {}])', ok=False)
        self.assertEqual(path.read_bytes(), b"PRESERVE ORIGINAL")

    def test_csv_and_xml_unicode_path_round_trips(self):
        for module in ("csv", "xml"):
            with self.subTest(module=module):
                path = "pasta a\u00e7\u00e3o/Jo\u00e3o \u65e5\u672c\u8a9e." + module
                value = '[{nome:"Lucas"}]' if module == "csv" else '{raiz:"Lucas"}'
                method = "write" if module == "csv" else "save"
                output = self.execute(f"import #{module}\n{module}.{method}({json.dumps(path,ensure_ascii=False)}, {value})\nmostrar({module}.read({json.dumps(path,ensure_ascii=False)}))")
                self.assertIn("Lucas", output)
                self.assertTrue((self.work / path).is_file())

    def test_builtin_server_port_validation_precedes_socket_operations(self):
        for port in ('"wrong"', "false", "70000", "12.5"):
            with self.subTest(port=port):
                self.assertIn("JL013", self.execute("criarApi(" + port + ")", ok=False))

    def test_wait_rejects_nonfinite_and_unrepresentable_deadlines(self):
        for expression in ('"1e308".toFloat() * "1e308".toFloat()', "9223372036854775808", "9000000000000000"):
            with self.subTest(expression=expression):
                self.assertIn("JL013", self.execute("import #math\nwait(" + expression + ")", ok=False))

    def test_generated_cpp_preserves_small_numeric_literals(self):
        source = self.work / "precision.jls"
        source.write_text("va n=0.0000001\nmostrar(n > 0)\nmostrar(n * 10000000)\n", encoding="utf8")
        output = self.work / "precision.exe"
        build = subprocess.run([str(EXE), "--no-color", "build", str(source), "--output", str(output)],
                               cwd=self.work, env=os.environ | {"JLS_NO_UPDATE_CHECK": "1"},
                               capture_output=True, text=True, encoding="utf8", timeout=120)
        self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
        run = subprocess.run([str(output)], capture_output=True, text=True, encoding="utf8", timeout=10)
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(run.stdout.splitlines(), ["1", "1"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
