"""Core consistency: real .jls files, CLI results and invalid-input diagnostics."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get("JLS_TEST_EXE", ROOT / "build/jls.exe"))


class CoreConsistency(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix="jls-core-consistency-")
        self.addCleanup(directory.cleanup)
        self.work = Path(directory.name)

    def execute(self, code, *, error=None, command="run"):
        script = self.work / "case.jls"
        script.write_text(code, encoding="utf-8")
        result = subprocess.run(
            [str(EXE), "--no-color", command, str(script)], cwd=self.work,
            env=os.environ | {"JLS_NO_UPDATE_CHECK": "1", "JLS_CONFIG_PATH": str(self.work / "config")},
            capture_output=True, text=True, encoding="utf-8", timeout=20,
        )
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, 1 if error else 0, output)
        if error:
            self.assertIn(error, output)
            self.assertNotIn("JL010", output)
            self.assertIn("case.jls", output)
        return result

    def lines(self, code, expected):
        def logical(line):
            return json.loads(line) if line.startswith(("[", "{")) else line
        self.assertEqual([logical(line) for line in self.execute(code).stdout.splitlines()],
                         [logical(line) for line in expected])

    def test_zero_based_get_and_brackets(self):
        self.lines('va a=[10,20,30]\nmostrar(a[0]); mostrar(a[1]); mostrar(a[2])\n'
                   'mostrar(a.pegar(0)); mostrar(a.get(1)); mostrar(a.pegar(2))',
                   ["10", "20", "30", "10", "20", "30"])

    def test_zero_based_mutation_and_end_boundary(self):
        self.lines('va a=[10,20,30]; a[1]=21; a.definir(0,11); a.set(2,31)\n'
                   'a.inserir(0,1); a.insert(a.length(),99); a.removerEm(1); a.removeAt(2)\n'
                   'mostrar(a); mostrar(a.pop(1)); mostrar(a.shift()); mostrar(a)',
                   ["[1,21,99]", "21", "1", "[99]"])

    def test_zero_based_search_and_callback_indices(self):
        self.lines('va a=[10,20,10]\nmostrar(a.indiceDe(10)); mostrar(a.lastIndexOf(10))\n'
                   'mostrar(a.encontrarIndice(func(v){return v==20}))\n'
                   'mostrar(a.map(func(v,i){return i})); '
                   'mostrar(a.reduce(func(acc,v,i){return acc+i},0))\n'
                   'mostrar(a.findIndex(func(v){return false})); mostrar(a.indexOf(99))',
                   ["0", "2", "1", "[0,1,2]", "3", "-1", "-1"])

    def test_zero_based_slice_fill_and_swap(self):
        self.lines('va a=[10,20,30,40]; mostrar(a.fatiar(0,2)); mostrar(a.slice(4,4))\n'
                   'a.preencher(7,1,3); a.trocar(0,3); mostrar(a)\n'
                   'mostrar([].slice(0,0)); va empty=[]; empty.insert(0,1); mostrar(empty)',
                   ["[10,20]", "[]", "[40,7,7,10]", "[]", "[1]"])

    def test_invalid_indices_never_alias_or_append(self):
        for index in ("-1", "3", "1.5", '"1"', "true", "null", "2147483648"):
            for expression in (f"[10,20,30].get({index})", f"va a=[10,20,30]; a[{index}]=4"):
                with self.subTest(expression=expression):
                    self.execute(expression, error="JL013")
        self.execute("[1].slice(0,2)", error="JL013")
        self.execute("va a=[]; a.insert(1,1)", error="JL013")

    def test_unicode_positions_are_code_points(self):
        self.lines('va s="aç😀é"\nmostrar(s.length()); mostrar(s[0]); mostrar(s[1]); '
                   'mostrar(s.charAt(2)); mostrar(s.codigo(2)); mostrar(s.fatiar(1,3))\n'
                   'mostrar(s.indexOf("😀")); mostrar(s.lastIndexOf("")); '
                   'mostrar(s.indexOf("")); mostrar("".slice(0)); mostrar("".indexOf(""))',
                   ["5", "a", "ç", "😀", "128512", "ç😀", "2", "5", "0", "", "0"])

    def test_composed_emoji_and_byte_counts(self):
        sample = "👩‍👩‍👦"
        self.lines(f'va s={json.dumps(sample, ensure_ascii=False)}\nmostrar(s.length()); '
                   'mostrar(s.codePoints().length()); mostrar(s.bytes().length()); '
                   'mostrar(s[0]); mostrar(s.slice(0,s.length())==s)',
                   [str(len(sample)), str(len(sample)), str(len(sample.encode())), "👩", "true"])

    def test_string_boundary_and_conversion_errors(self):
        for expression in ('"abc"[3]', '""[0]', '"abc".slice(0,4)', '"abc".charAt(-1)'):
            with self.subTest(expression=expression):
                self.execute(expression, error="JL013")
        for expression in ('"12x".toInt()', '"NaN".toFloat()', '"maybe".toBool()'):
            self.execute(expression, error="JL004")

    def test_variable_aliases_are_mutable_and_redeclarable(self):
        for keyword in ("va", "let", "ins"):
            with self.subTest(keyword=keyword):
                self.lines(f'{keyword} n=1; n=2; {keyword} n=3; mostrar(n)', ["3"])

    def test_variable_shadowing_and_outer_assignment(self):
        self.lines('va n=1; func change(){n=2; let n=8; n=9; return n}\n'
                   'mostrar(change()); mostrar(n); if(true){ins block=7}\n mostrar(block)',
                   ["9", "2", "7"])
        self.execute('missing=1', error="JL001")
        self.execute('func local(){va inner=1}\n local(); mostrar(inner)', error="JL001")

    def test_functions_returns_defaults_closures_and_recursion(self):
        self.lines('func factorial(n){if(n<=1){return 1}\n retorne n*factorial(n-1)}\n'
                   'func factory(start=2){va n=start; return func(step=1){n=n+step; return n}}\n'
                   'va counter=factory(); mostrar(factorial(5)); mostrar(counter()); mostrar(counter(2))\n'
                   'func defaults(a,b=a+1){return b}\n mostrar(defaults(4))\n'
                   'func early(){for(va i=0;i<5;i++){if(i==2){retorne i}}\n return 99}\n mostrar(early())',
                   ["120", "3", "5", "5", "2"])

    def test_function_argument_and_declaration_errors(self):
        for code in ('func f(a,b){return a+b}\n f(1)', 'func f(a){return a}\n f(1,2)',
                     'func f(a){return a}\n f(a:1,b:2)', 'func f(a,a){return a}',
                     'func f(a=1,b){return a}', 'mostrar(f()); func f(){return 1}'):
            with self.subTest(code=code):
                result = self.execute(code, error="JL")
                self.assertNotEqual(result.returncode, 0)

    def test_async_bilingual_returns_and_error_propagation(self):
        self.lines('async func value(){return 6}\nfluxo func soma(){va n=aguarda value(); retorne n+1}\n'
                   'async func main(){mostrar(await soma()); try{await failed()}catch(e){mostrar(e)}}\n'
                   'async func failed(){throw "falha"}\n main()', ["7", "falha"])
        self.execute('mostrar(await 1)', error="AsyncContextError")

    def test_conditions_and_nested_else_if(self):
        self.lines('va n=0; func touch(){n=n+1; return true}\n'
                   'if(false && touch()){mostrar("WRONG")}else if(false){mostrar("WRONG")}'
                   'else if(true || touch()){mostrar("ok")}else{mostrar("WRONG")}\n'
                   'se(false){mostrar("WRONG")}senao se(n==0){mostrar("pt")}senao{mostrar("WRONG")}\n'
                   'mostrar(n)', ["ok", "pt", "0"])
        self.execute('if () { mostrar(1) }', error="JL003")

    def test_nested_loops_break_continue_and_finally(self):
        self.lines('va total=0; for(va i=0;i<3;i++){for(va j=0;j<4;j++){'
                   'if(j==1){continue}\n if(j==3){break}\n total=total+1}}\n'
                   'mostrar(total); va n=0; enquanto(n<3){n++; tente{continuar}finalmente{mostrar(n)}}',
                   ["6", "1", "2", "3"])

    def test_switch_default_is_fallback_regardless_of_position(self):
        self.lines('switch(2){default{mostrar("WRONG")}case 2{mostrar("match")}}\n'
                   'escolha(3){padrao{mostrar("fallback")}caso 2{mostrar("WRONG")}}',
                   ["match", "fallback"])

    def test_switch_break_does_not_break_enclosing_loop(self):
        self.lines('for(va i=0;i<2;i++){switch(i){case 0{mostrar("zero"); break}'
                   'default{mostrar("one"); break}}\n mostrar("tail")}\n'
                   'va n=0; for(va i=0;i<2;i++){switch(i){case 0{continue}}\n n=n+1}\n mostrar(n)',
                   ["zero", "tail", "one", "tail", "1"])

    def test_invalid_control_flow_is_rejected_during_parsing(self):
        for code in ('break', 'continue', 'return 1', 'retorne',
                     'while(false){func f(){break}}', 'for(;false;){va f=func(){continue}}',
                     'switch(1){case 1{continue}}', 'switch(1){default{} default{}}'):
            for command in ("run", "lint"):
                with self.subTest(code=code, command=command):
                    self.execute(code, error="JL003", command=command)

    def test_objects_missing_null_paths_freeze_and_shared_copies(self):
        self.lines('va o={n:null,child:{value:1}}\n mostrar(o.get("n",9)); mostrar(o.get("absent",9))\n'
                   'va shallow=o.copy(); shallow.child.value=2; mostrar(o.child.value)\n'
                   'va deep=o.deepClone(); deep.child.value=3; mostrar(o.child.value)\n'
                   'o.freeze(); o.child.value=4; mostrar(o.child.value); mostrar(o.isFrozen())\n'
                   'va p={}\n p.setPath("a.b",7); mostrar(p.getPath("a.b")); mostrar(p.removePath("a.b")); '
                   'mostrar(p.removePath("a.b"))',
                   ["null", "9", "2", "2", "4", "true", "7", "true", "false"])
        for code in ('va o={}\n o.freeze(); o.x=1', 'va o={}\n o.x=o',
                     'va a=[]; a.append(a)', 'va o={}\n o.setPath("a..b",1)',
                     'va o={a:1}\n o.setPath("a.b",2)'):
            with self.subTest(code=code):
                self.execute(code, error="JL")

    def test_callback_mutation_uses_original_snapshot(self):
        self.lines('va a=[10,20,30]; va seen=[]; '
                   'a.forEach(func(v,i){seen.append(i); a.clear()}); mostrar(seen); mostrar(a)\n'
                   'va o={a:1,b:2}\n va mapped=o.map(func(v,k){o.clear(); return v+1}); '
                   'mostrar(mapped); mostrar(o)', ["[0,1,2]", "[]", '{"a":2,"b":3}', "{}"])

    def test_import_aliases_repetition_and_deprecation(self):
        result = self.execute('import [#math,#json,#fs]; import #math; import #json as dados; '
                              'import #math como math; import #file as antigo; '
                              'import #file as legado; mostrar(math.raiz(81)); '
                              'mostrar(dados.parse("true")); fs.write("aliases.txt","mesmo arquivo"); '
                              'mostrar(antigo.read("aliases.txt")); legado.append("aliases.txt","!"); '
                              'mostrar(fs.read("aliases.txt"))')
        self.assertEqual(result.stdout.splitlines(), ["9", "true", "mesmo arquivo", "mesmo arquivo!"])
        self.assertEqual(result.stderr.count("DeprecatedModuleWarning"), 2)
        self.execute('va math=42; import #math', error="JL")
        self.execute('va system=42; import #system', error="JL")
        self.execute('import #does_not_exist', error="JL002")

    def test_source_imports_are_once_only_and_cycles_fail(self):
        (self.work / "module.jls").write_text('calls=calls+1', encoding="utf8")
        self.lines('va calls=0; import "./module.jls"; import "./module.jls"; mostrar(calls)', ["1"])
        (self.work / "a.jls").write_text('import "./b.jls"', encoding="utf8")
        (self.work / "b.jls").write_text('import "./a.jls"', encoding="utf8")
        self.execute('import "./a.jls"', error="circular")

    def test_exceptions_finally_and_real_command_context(self):
        self.lines('func f(){try{return 1}finally{return 2}}\n mostrar(f())\n'
                   'try{[1].pegar(9)}catch(e){mostrar(e.code); mostrar(e.function)}\n'
                   'tente{"a".caractere(2)}capture(e){mostrar(e.codigo); mostrar(e.funcao)}\n'
                   'try{throw "mensagem"}catch(e){mostrar(e)}finally{mostrar("fim")}',
                   ["2", "JL013", "list.pegar", "JL013", "string.caractere", "mensagem", "fim"])

    def test_unary_minus_requires_a_number(self):
        self.lines('mostrar(-2); mostrar(-(-2))', ["-2", "2"])
        for value in ('"text"', "true", "null", "[]", "{}"):
            with self.subTest(value=value):
                self.execute(f'mostrar(-{value})', error="JL004")

    def test_recursion_limit_is_controlled_and_unwinds_the_counter(self):
        self.lines('func recur(n){if(n==0){return 1} return recur(n-1)}\n'
                   'mostrar(recur(127))\n'
                   'try{recur(10000)}catch(e){mostrar(e.code); mostrar(e.message)}\n'
                   'mostrar(recur(20))',
                   ["1", "JL013", "RecursionLimitError: chamadas de funcao excedem o limite seguro de 128 niveis.", "1"])
        self.execute('func first(){return second()}\nfunc second(){return first()}\nfirst()',
                     error="RecursionLimitError")


if __name__ == "__main__":
    unittest.main(verbosity=2)
