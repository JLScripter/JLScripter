"""Real .jls execution of every String contract, Unicode, errors and limits. Offline."""
import json
import os
import re
from pathlib import Path
import subprocess
import tempfile
import unicodedata
import unittest

ROOT = Path(__file__).resolve().parents[3]
JLS = Path(os.environ.get("JLS_TEST_EXE", ROOT / "build/jls.exe"))


class StringRuntimeTests(unittest.TestCase):
    def execute(self, source):
        return subprocess.run([str(JLS), "--no-color", "run", str(source)], cwd=ROOT,
                              env=os.environ | {"JLS_NO_UPDATE_CHECK": "1"}, capture_output=True,
                              text=True, encoding="utf-8", errors="replace", timeout=90)

    def test_all_contracts_aliases_and_edges(self):
        for name in ("contracts", "semantics", "errors"):
            with self.subTest(script=name):
                result = self.execute(ROOT / "tests/e2e/runtime/strings" / (name + ".jls"))
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                self.assertIn("STRINGS_" + name.upper() + "_OK", result.stdout)
                if name == "contracts":
                    contracts = (ROOT / "src/runtime/text/string_methods.def").read_text(encoding="utf8")
                    names = {name for pair in re.findall(r'^JLS_METHOD\(STRING,\s*\w+,\s*"([^"]+)",\s*"([^"]+)"', contracts, re.M) for name in pair}
                    actual = re.findall(r'OK STRING\.([^\r\n]+)', result.stdout)
                    self.assertEqual(set(actual), names)
                    self.assertEqual(len(actual), len(names))

    def test_invalid_utf8_from_real_files(self):
        with tempfile.TemporaryDirectory(prefix="jls-strings-invalid-") as directory:
            path = Path(directory)
            bad = path / "bad.txt"
            script = path / "bad.jls"
            script.write_text('import #file\nva text=file.read(' + json.dumps(bad.as_posix()) +
                              ')\nmostrar(text.length())\n', encoding="utf-8")
            for data in (b"\xff", b"\xc0\x80", b"\xed\xa0\x80", b"\xf4\x90\x80\x80", b"\xe2\x82", b"\x80"):
                with self.subTest(data=data):
                    bad.write_bytes(data)
                    result = self.execute(script)
                    self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                    self.assertIn("StringEncodingError", result.stdout + result.stderr)
                    self.assertIn("JL004", result.stdout + result.stderr)

    def test_unicode_samples_and_full_case_mapping_reference(self):
        with tempfile.TemporaryDirectory(prefix="jls-strings-unicode-") as directory:
            path = Path(directory)
            lines = ["import [#file, #test, #json]"]
            for sample in ("ação", "coração", "João", "ç", "á", "日本語", "😀", "e\u0301", "👩‍👩‍👦"):
                text = json.dumps(sample, ensure_ascii=False)
                reversed_text = json.dumps(sample[::-1], ensure_ascii=False)
                lines += [f"test.equal({text}.tamanho(),{len(sample)})",
                          f"test.equal({text}.inverter(),{reversed_text})",
                          f"test.equal({text}.fatiar(0),{text})",
                          f"test.equal({text}.dividir(\"\").juntar(\"\"),{text})"]
            # Pinned UCD tables are checked in. Differential checks are valid
            # against the matching local Python UCD, never a downloaded dataset.
            if unicodedata.unidata_version == "16.0.0":
                for operation in ("upper", "lower", "title", "casefold"):
                    value = "".join(chr(cp) for cp in range(0x110000)
                                    if not 0xD800 <= cp <= 0xDFFF and getattr(chr(cp), operation)() != chr(cp))
                    input_path, expected_path = path / (operation + ".txt"), path / (operation + "-expected.txt")
                    input_path.write_text(value, encoding="utf-8")
                    # capitalize per code point checks the full title mapping;
                    # the public title method has explicitly chosen boundaries.
                    expected = "".join(c.title() for c in value) if operation == "title" else getattr(value, operation)()
                    expected_path.write_text(expected, encoding="utf-8")
                    expression = f"file.read({json.dumps(input_path.as_posix())})"
                    reference = f"file.read({json.dumps(expected_path.as_posix())})"
                    if operation == "casefold": lines.append(f"test.equal({expression}.equalsIgnoreCase({reference}),true)")
                    elif operation == "title": lines.append(f"test.equal({expression}.split(\"\").map(func(c){{return c.capitalize()}}).join(\"\"),{reference})")
                    else: lines.append(f"test.equal({expression}.{operation}(),{reference})")
            lines.append('mostrar("STRINGS_UNICODE_REFERENCE_OK")')
            script = path / "unicode.jls"
            script.write_text("\n".join(lines), encoding="utf-8")
            result = self.execute(script)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("STRINGS_UNICODE_REFERENCE_OK", result.stdout)

    def test_memory_and_linear_search_limits(self):
        with tempfile.TemporaryDirectory(prefix="jls-strings-limits-") as directory:
            script = Path(directory) / "limits.jls"
            script.write_text('''import #test
va large="a".repeat(8388608)
test.equal(large.length(),8388608)
test.equal("a".repeat(65536).bytes().length(),65536)
va repetitive="a".repeat(150000)+"b"
va needle="a".repeat(60000)+"b"
test.equal(repetitive.indexOf(needle),90000)
test.equal(repetitive.replaceAll(needle,"x").length(),90001)
mostrar("STRINGS_LIMITS_OK")
''', encoding="utf-8")
            result = self.execute(script)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("STRINGS_LIMITS_OK", result.stdout)

    def test_native_literal_and_explicit_method_support_boundary(self):
        with tempfile.TemporaryDirectory(prefix="jls-strings-native-") as directory:
            work = Path(directory)
            plain = work / "literal.jls"
            plain.write_text('mostrar("""ação 😀\nlinha "2"\n""")\nmostrar("A\\0B")\n', encoding="utf-8", newline="\n")
            built = subprocess.run([str(JLS), "--no-color", "build", str(plain)], cwd=work,
                                   env=os.environ | {"JLS_NO_UPDATE_CHECK": "1"},
                                   capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=90)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            executable = work / "build" / "literal.exe"
            output = subprocess.run([str(executable)], capture_output=True, timeout=10)
            self.assertEqual(output.returncode, 0)
            self.assertIn("ação 😀\nlinha \"2\"".encode("utf-8"), output.stdout.replace(b"\r\n", b"\n"))
            self.assertIn(b"A\x00B", output.stdout)
            unsupported = work / "method.jls"
            unsupported.write_text('mostrar("abc".upper())', encoding="utf-8")
            result = subprocess.run([str(JLS), "--no-color", "build", str(unsupported)], cwd=work,
                                    env=os.environ | {"JLS_NO_UPDATE_CHECK": "1"},
                                    capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=30)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("nao suportada", result.stdout + result.stderr)
            self.assertFalse((work / "build" / "method.exe").exists())

    def test_escape_heavy_literal_cannot_bypass_the_lexer_limit(self):
        with tempfile.TemporaryDirectory(prefix="jls-strings-lexer-") as directory:
            script = Path(directory) / "literal.jls"
            script.write_text('mostrar("' + r'\n' * (1024 * 1024 + 1) + '")', encoding="utf-8")
            result = self.execute(script)
            self.assertEqual(result.returncode, 1)
            self.assertIn("limite seguro de 1 MiB", result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
