"""Real interpreter contracts for Native Core + Flow V1."""
import json
import math
import os
from pathlib import Path
import subprocess
import shutil
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[3]
EXE=Path(os.environ.get('JLS_TEST_EXE',ROOT/'build/jls.exe'))

class Flow(unittest.TestCase):
    @unittest.skipUnless(sys.platform=='win32','Windows runtime bundler only')
    def test_windows_runtime_bundle_executes_flow_extract_and_calc(self):
        if not shutil.which('cmake') or not any(shutil.which(name) for name in ['g++','clang++','cl']):
            self.skipTest('Windows bundler toolchain not on PATH')
        script=self.work/'app.jls'
        script.write_text('''import #calc
func dobro(n){retorne n*2}
va {nome} << {nome:"Lucas"}
mostrar(10
 >> dobro
 >> somar(5)
 >> multiplicar(2))
mostrar(nome)
mostrar(calc.avaliar("2*(5+3)^2"))''',encoding='utf8')
        built=subprocess.run([str(Path(EXE).resolve()),'--no-color','build',str(script),'--target','windows'],capture_output=True,text=True,encoding='utf8',timeout=30)
        self.assertEqual(built.returncode,0,built.stdout+built.stderr)
        artifact=self.work/'dist/windows/app/app.exe'
        self.assertTrue(artifact.is_file())
        executed=subprocess.run([str(artifact)],cwd=self.work,capture_output=True,text=True,encoding='utf8',timeout=20,env=os.environ|{'JLS_NO_UPDATE_CHECK':'1'})
        self.assertEqual(executed.returncode,0,executed.stdout+executed.stderr)
        self.assertEqual(executed.stdout.splitlines(),['50','Lucas','128'])

    def test_async_steps_are_rejected_explicitly(self):
        self.run_code('async func later(n){retorne n}\n10 >> later',error='JL-FLOW-002')
        self.run_code('async func later(n){retorne n}\nlater(10) >> somar(1)',error='JL-FLOW-001')
        self.run_code('async func later(n){retorne n}\n[1] >> mapear(later)',error='JL-FLOW-002')

    def test_bytecode_does_not_confuse_text_with_flow(self):
        script=self.work/'operator_text.jls'
        script.write_text('mostrar(">> <<")\n// 10 >> somar(1)',encoding='utf8')
        output=self.work/'operator_text.jlb'
        for args in [['compile',str(script),'-o',str(output)],['verify-bytecode',str(output)]]:
            result=subprocess.run([str(Path(EXE).resolve()),'--no-color',*args],capture_output=True,text=True,encoding='utf8',timeout=20)
            self.assertEqual(result.returncode,0,result.stdout+result.stderr)

    def test_qualified_collection_steps(self):
        self.run_code('''va a=[1]
mostrar(2 >> a.adicionar(3))
mostrar(a)
mostrar(0 >> a.fatiar(2))
mostrar("b" >> "abc".contem())
va o={run:func(n){return n+1}}
mostrar(3 >> o.run)''',['[1, 2, 3]','[1, 2, 3]','[1, 2]','true','4'])
        self.run_code('''va a=[1];va log=""
func source(){log=log+"I";retorne 2}
func receiver(){log=log+"R";retorne a}
func argument(){log=log+"A";retorne 3}
mostrar(source() >> receiver().adicionar(argument()))
mostrar(log);mostrar(a)''',['[1, 2, 3]','IRA','[1, 2, 3]'])

    def test_backends_reject_flow_inside_functions_and_extract(self):
        exe=Path(EXE).resolve()
        cases=['func f(){retorne 1 >> somar(2)}\nmostrar(f())',
               'va {nome} << {nome:"Lucas"};mostrar(nome)',
               'func f(){va [a] << [1];retorne a}\nmostrar(f())']
        for mode in ['compile','build']:
            for i,source in enumerate(cases):
                script=self.work/(mode+str(i)+'.jls');script.write_text(source,encoding='utf8')
                output=self.work/(mode+str(i)+('.jlb' if mode=='compile' else '.exe'))
                result=subprocess.run([str(exe),'--no-color',mode,str(script),'-o',str(output)],capture_output=True,text=True,encoding='utf8',timeout=20)
                with self.subTest(mode=mode,source=source):
                    self.assertNotEqual(result.returncode,0,result.stdout+result.stderr)
                    self.assertIn('jls run',result.stdout+result.stderr)
                    self.assertFalse(output.exists(),'Unsupported backend created an output artifact')

    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix='jls-flow-v1-')
        self.addCleanup(self.temp.cleanup)
        self.work=Path(self.temp.name)
    def run_code(self,code,expected=None,error=None):
        path=self.work/'app.jls';path.write_text(code,encoding='utf8')
        result=subprocess.run([str(EXE),'--no-color','run',str(path)],cwd=self.work,
            capture_output=True,text=True,encoding='utf8',timeout=15,
            env=os.environ|{'JLS_NO_UPDATE_CHECK':'1','JLS_CONFIG_PATH':str(self.work/'config')})
        output=result.stdout+result.stderr
        self.assertEqual(result.returncode,1 if error else 0,output)
        if error:self.assertIn(error,output)
        if expected is not None:self.assertEqual(result.stdout.splitlines(),expected,output)
        return result
    def test_five_acceptance_programs(self):
        self.run_code((ROOT/'tests/modules/flow/acceptance.jls').read_text(encoding='utf8'),
            ['[20, 40, 50, 60]','50','Lucas','19','[10, 15, 20, 25]','LUCAS','600'])
    def test_arrow_functions_closures_collections_and_pipeline(self):
        source = (ROOT/'tests/e2e/runtime/functions/arrow_functions.jls').read_text(encoding='utf8')
        self.run_code(source, ['20', '15', '100', '12', '[2, 4, 6]', '[2, 3]', '25'])
        self.run_code('va f=(a,a) -> a', error='JL')
        self.run_code('va f=(a) -> a\nmostrar(f())', error='JL013')
    def test_jlb_manifest_bindings_and_binary_coexistence(self):
        (self.work/'other.jls').write_text('mostrar("nao executar")', encoding='utf8')
        manifest=self.work/'bibliotecas.jlb'
        manifest.write_text('imports { #json: "dados" }\nJLScript(src=["app.jls", "other.jls"]);', encoding='utf8')
        (self.work/'old.jlb').write_bytes(b'JLSB'+bytes(64))
        self.run_code('mostrar(dados.stringify({n:3}))', ['{"n":3}'])
        check=subprocess.run([str(Path(EXE).resolve()),'--no-color','check',str(self.work/'app.jls'),'--deep'],cwd=self.work,capture_output=True,text=True,encoding='utf8',timeout=20)
        self.assertEqual(check.returncode,0,check.stdout+check.stderr)
        bytecode = self.work / 'main.jlb'
        self.cli('compile', 'app.jls', '-o', str(bytecode))
        self.cli('verify-bytecode', str(bytecode))
        self.assertIn(b'IMPORT #json AS dados\n', bytecode.read_bytes())
        original = manifest.read_bytes()
        self.cli('compile', 'app.jls', '-o', str(manifest), error='nao e bytecode')
        self.assertEqual(original, manifest.read_bytes())
        self.cli('build', 'app.jls', error='JLBBackendUnavailable')
        self.run_code('va dados=1\nmostrar(dados)', error='JLBConflictError')
        self.run_code('import #cli como dados\nmostrar(1)', error='JLBConflictError')
        self.run_code('import #json como dados\nmostrar(dados.stringify({n:3}))', ['{"n":3}'])
        (self.work/'jls.json').write_text('{}',encoding='utf8')
        nested=self.work/'src';nested.mkdir()
        nested_file=nested/'nested.jls';nested_file.write_text('mostrar(dados.stringify({n:4}))',encoding='utf8')
        manifest.write_text('imports { #json:"dados" } JLScript(src=["app.jls", "src/nested.jls"]);',encoding='utf8')
        nested_run=subprocess.run([str(Path(EXE).resolve()),'--no-color','run',str(nested_file)],cwd=self.work,capture_output=True,text=True,encoding='utf8',timeout=15)
        self.assertEqual(nested_run.returncode,0,nested_run.stdout+nested_run.stderr)
        self.assertEqual(nested_run.stdout.strip(),'{"n":4}')
        manifest.write_text('imports { #json:"dados" #json:"dados" } JLScript(src="app.jls");',encoding='utf8')
        self.run_code('mostrar(1)', error='alias duplicado')
        manifest.write_text('imports { #inexistente:"foo" } JLScript(src="app.jls");',encoding='utf8')
        self.run_code('mostrar(1)', error='biblioteca oficial inexistente')
    def cli(self, *args, error=None):
        result = subprocess.run([str(Path(EXE).resolve()), '--no-color', *args], cwd=self.work,
                                capture_output=True, text=True, encoding='utf8', timeout=45,
                                env=os.environ | {'JLS_NO_UPDATE_CHECK': '1'})
        if error:
            self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn(error, result.stdout + result.stderr)
        else:
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result

    def test_file_local_manifest_scopes(self):
        (self.work/'a.jlb').write_text('imports { #json:"m" } JLScript(src="helper.jls")')
        (self.work/'b.jlb').write_text('imports { #calc:"m" } JLScript(src="app.jls")')
        (self.work/'helper.jls').write_text(
            'import "leaf.jls"\nfunc serialize(v){retorne m.stringify(v)}\n'
            'va serial = (v) -> m.stringify(v)\nva shared = 14')
        (self.work/'leaf.jls').write_text('va nested = 2')
        self.run_code('import "helper.jls"\nmostrar(serialize([3]));mostrar(serial([2]));'
                      'mostrar(m.raiz(25));mostrar(shared+nested)', ['[3]', '[2]', '5', '16'])
        self.cli('check', 'app.jls', '--deep')
        (self.work/'leaf.jls').write_text('mostrar(m)')
        self.cli('check', 'app.jls', '--deep', error='JL009')
        self.cli('run', 'app.jls', error='Variavel nao encontrada')
        (self.work/'leaf.jls').write_text('import "app.jls"')
        self.cli('run', 'app.jls', error='circular')
        (self.work/'leaf.jls').write_text('va nested=2')
        (self.work/'helper.jls').write_text('va m=1')
        self.cli('check', 'app.jls', '--deep', error='JLBConflictError')

    @unittest.skipUnless(sys.platform == 'win32', 'Windows runtime bundler only')
    def test_packaged_manifest_uses_only_reachable_sources(self):
        (self.work/'extra.jls').write_text('mostrar("UNREACHABLE")')
        (self.work/'helper.jls').write_text('func serialize(v){retorne data.stringify(v)}')
        (self.work/'app.jls').write_text('import "helper.jls"\nmostrar(serialize([4]))')
        manifest = self.work/'library.jlb'
        manifest.write_text('imports { #json:"data" } JLScript(src=["helper.jls","extra.jls"])')
        package = self.work/'output'/'tool.exe'
        self.cli('build', 'app.jls', '--target', 'windows', '--output', str(package))
        self.assertFalse(list(package.parent.rglob('extra.jls')))
        deployed = list(package.parent.rglob('library.jlb'))
        self.assertEqual(len(deployed), 1)
        self.assertNotIn('extra.jls', deployed[0].read_text())
        manifest.unlink()
        (self.work/'helper.jls').unlink()
        run = subprocess.run([str(package)], cwd=self.work, capture_output=True, text=True, timeout=20)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertEqual(run.stdout.strip(), '[4]')

    def test_order_once_shadow_and_named(self):
        self.run_code('''va log=""
func input(){log=log+"I";retorne 10}
func arg(){log=log+"A";retorne 5}
func plus(a,b){log=log+"F";retorne a+b}
func finish(n){log=log+"Z";retorne n*2}
mostrar(input()
 >> plus(arg())
 >> finish)
mostrar(log)
func somar(a,b){retorne a-b}
mostrar(10 >> somar(3))
func sub(a,b){retorne a-b}
mostrar(20 >> sub(b=4))''',['30','IAFZ','7','16'])
    def test_qualified_and_anonymous(self):
        self.run_code('''import #json
func plus(a,b){retorne a+b}
va funcs=[plus]
mostrar(10 >> funcs[0])''',error='JL013')
        self.run_code('''import #json
va objeto={nome:"Lucas",n:3}
mostrar(objeto
 >> json.stringify()
 >> json.parse()
 >> func(x){retorne x.nome})
mostrar(10 >> func(x){retorne x+1})
va holder={f:func(x,y){retorne x*y}}
mostrar(3 >> holder.f(4))''',['Lucas','11','12'])
    def test_null_boolean_function_value(self):
        self.run_code('''func identidade(x){retorne x}
func isNull(x){retorne x==null}
func apply(f){retorne f(3)}
func dobro(x){retorne x*2}
mostrar(null
 >> identidade
 >> isNull)
mostrar(true >> identidade)
mostrar(dobro >> apply)''',['true','true','6'])
    def test_precedence_nested_and_parentheses(self):
        self.run_code('''func id(x){retorne x}
mostrar(1+2*3 >> somar(1))
mostrar((10 >> somar(2))*3)
mostrar(10 >> somar(2 >> multiplicar(3)))
mostrar(1<2 && true >> id)''',['8','36','16','true'])
    def test_strings_reuse_unicode(self):
        self.run_code('''mostrar("  Lucas  "
 >> limparEspacos
 >> maiusculo)
mostrar("hello world"
 >> upper()
 >> replace("WORLD","JLSCRIPT"))
mostrar("  ação  "
 >> trim()
 >> upper())''',['LUCAS','HELLO JLSCRIPT','AÇÃO'])
    def test_lists_mutation_and_transformation(self):
        self.run_code('''va a=[1,2,3]
mostrar(a.adicionar(4,5))
va b=a >> filtrar(func(x){retorne x>=3})
mostrar(a)
mostrar(b)
va c=a
 >> remover(2,4)
 >> ordenar()
c.adicionar(99)
mostrar(a.tamanho())
mostrar(a)
va d=[]
 >> prepend(2,3)
 >> insert(0,0,1)
mostrar(d)''',['null','[1, 2, 3, 4, 5]','[3, 4, 5]','4','[1, 3, 5, 99]','[0, 1, 2, 3]'])
    def test_multiargs_indices_and_atomicity(self):
        self.run_code('''va a=[10,20,30,40,50]
a.removerEm(1,3,1)
mostrar(a)
a.adicionarInicio(1,2)
a.inserir(2,3,4)
mostrar(a)
va b=[1,2]
tenta { b.inserir(1,9,b) } pegar(e) { mostrar(e.code) }
mostrar(b)
tenta { b.removerEm(0,100) } pegar(e) { mostrar(e.code) }
mostrar(b)
va c=[1,1,2]
mostrar(c.remover(1,1,8))
mostrar(c)
mostrar(c.remover(9,10))
mostrar(c.definir(0,7))
mostrar(c)''',['[10, 30, 50]','[1, 2, 3, 4, 10, 30, 50]','JL004','[1, 2]','JL013','[1, 2]','true','[2]','false','7','[7]'])
    def test_extract_once_no_mutation_scope(self):
        self.run_code('''va calls=0
func source(){calls=calls+1;retorne {nome:"Lucas",idade:19}}
va {nome,idade} << source()
mostrar(calls)
mostrar(nome)
mostrar(idade)
va nums=[10,20,30]
let [a,b] << nums
mostrar(a)
mostrar(b)
mostrar(nums)
func local(){va {nome} << {nome:"Dentro"};retorne nome}
mostrar(local())
mostrar(nome)''',['1','Lucas','19','10','20','[10, 20, 30]','Dentro','Lucas'])
    def test_extract_failure_atomicity(self):
        self.run_code('''va a=77
va missing=88
tenta { va {a,missing} << {a:1} } pegar(e) { mostrar(e.code) }
mostrar(a)
mostrar(missing)
tenta { va [a,missing] << [1] } pegar(e) { mostrar(e.code) }
mostrar(a)
mostrar(missing)''',['JL-FLOW-003','77','88','JL-FLOW-003','77','88'])
        for source in ['va {a,a} << {a:1}','va [a,a] << [1,2]','va {a} << [1]','va [a] << {}','va [a] << []']:
            with self.subTest(source=source):self.run_code(source,error='JL-FLOW-003')
    def test_chained_extract_paths_and_layout(self):
        self.run_code('''va chamadas=0
func origem(){chamadas++;retorne {dados:{usuario:{nome:"Lucas",email:"jls"}}}}
va {nome,email}
 << origem()
 << dados
 << usuario
mostrar(nome);mostrar(email);mostrar(chamadas)''', ['Lucas','jls','1'])
        self.run_code('va {nome} << {usuario:{nome:"x"}} << usuario',error='ExtractLayoutError')
        self.run_code('va {nome}\n << {dados:{usuario:{nome:"x"}}}\n  << dados\n  << usuario',error='ExtractAlignmentError')
        self.run_code('va {nome}\n << {dados:{}}\n << dados\n << ausente',error='ObjectKeyError')
    def test_question_operator_conditions(self):
        self.run_code('''va idade=19
va ativo=true
if ((idade >= 18?) e ativo?) { mostrar("sim") }
va i=0
while(i < 2?){i++}
mostrar(i)
for(va j=0;j<2?;j++){mostrar(j)}''',['sim','2','0','1'])
        for source in ['va nome="Lucas"?', 'if(true??){mostrar(1)}', 'if(true? 1 : 2){}', 'if(bool(true?)){}', 'if([true?]){}', 'if((()->true?)()){}']:
            with self.subTest(source=source): self.run_code(source,error='JL')
        self.run_code('va e=1\nmostrar(2)\ne=3\nmostrar(e)', ['2','3'])
    def test_unsigned_32_bit_shift_operators(self):
        self.run_code('''mostrar(1 <<< 4)
mostrar(4294967295 >>> 31)
mostrar(4294967295 <<< 1)
mostrar(1 + 1 <<< 2 == 8)
mostrar(1 <<< 0)''', ['16','1','4294967294','true','1'])
        for expression in ['-1 <<< 1','1 <<< 32','1.5 >>> 1','1 <<< -1','4294967296 >>> 1','1 <<< "x"']:
            with self.subTest(expression=expression): self.run_code('mostrar('+expression+')',error='JL')
    def test_math_native_and_compatibility(self):
        self.run_code('''mostrar(raiz(144))
mostrar(somar(10,20))
mostrar(multiplicar(5,4))
mostrar(media([7,8,9]))
mostrar(10
 >> somar(5)
 >> multiplicar(2)
 >> subtrair(10))
mostrar(dividir(20,4))
mostrar(resto(11,3))
mostrar(potencia(2,3))
mostrar(produtoEscalar([1,2,3],[4,5,6]))
mostrar(determinante([[1,2],[3,4]]))
mostrar(inversa([[1,0],[0,2]]))
mostrar(PI>3 && PI<4 && E>2 && E<3)
mostrar(add(3,4))
mostrar(inteiroAleatorio(3,3))
mostrar(decimalAleatorio(2,2))''',['12','30','20','8','20','5','2','8','32','-2','[[1, 0], [0, 0.5]]','true','7','3','2'])
        result=self.run_code('''import #math
import #math as antigo
import #calc
mostrar(math.raiz(81))
mostrar(calc.raiz(81))
mostrar(antigo.info().version)
mostrar(calc.info().version)
mostrar(calc.info().initialized)
mostrar(calc.info().expressionEvaluation)''',['9','9','2.0.0-dev','2.0.0-dev','true','true'])
        self.assertEqual(result.stderr.count('DeprecatedModuleWarning'),1)
    def test_errors_stop_chain_location(self):
        result=self.run_code('''func after(x){mostrar("NEVER");retorne x}
va result=10
 >> maiusculo()
 >> after''',error='JL-FLOW-001')
        self.assertNotIn('NEVER',result.stdout)
        self.assertIn('Etapa: 1',result.stderr)
        self.assertIn('Linha: 3',result.stderr)
        for expression in ['10 >> desconhecida','10 >> 4','va f=4;10 >> f','10 >> dividir(0)','10 >> somar()']:
            with self.subTest(expression=expression):self.run_code(expression,error='JL')
    def test_syntax_errors_and_removed_bitshift(self):
        for source in ['va {} << {}','va [] << []','va {x}=1','va {a:b} << {}','va [a,...b] << []','va x=8<<1','va x=8>>1','10 >>','10 >> somar(1) + 2']:
            with self.subTest(source=source):self.run_code(source,error='JL')
    def test_multistage_pipeline_requires_a_new_line(self):
        result=self.run_code('mostrar(10 >> somar(1) >> multiplicar(2))',error='PipelineLayoutError')
        self.assertIn('Linha: 1',result.stdout+result.stderr)
        self.run_code("""mostrar(10 >> somar(1)
 >> multiplicar(2))""",error='PipelineLayoutError')
        self.run_code("""mostrar(10
  >> somar(1) >> multiplicar(2))""",error='PipelineLayoutError')
        self.run_code("""mostrar(10
  >> somar(1)
   >> multiplicar(2))""",error='PipelineAlignmentError')
        self.run_code("""mostrar(10
  >> somar(1)
  >> multiplicar(2))""",['22'])
        self.run_code("""mostrar(10
  >> somar(1)
  >> multiplicar(2)
  >> subtrair(2))""",['20'])
    def test_portuguese_loop_aliases_reuse_safe_control_flow(self):
        self.run_code('''va i=0
va total=0
enquanto(infinito){
 i++
 se(i==2){pular}
 total=total+i
 se(i==3){parar}
}
mostrar(total)''',['4'])
    def test_math_domains(self):
        for expression in ['dividir(1,0)','resto(1,0)','potencia(-2,0.5)','potencia(0,-1)','raiz(-1)','log(0)','multiplicar("x",2)']:
            with self.subTest(expression=expression):self.run_code(expression,error='JL')
    def test_flow_bound(self):
        self.run_code('func id(x){retorne x}\nva x=1'+('\n >> id'*4097),error='PipelineLimitError')
    def test_legacy_catalog_preserved(self):
        baseline=json.loads((ROOT/'tests/fixtures/math-legacy-surface.json').read_text())
        metadata=json.loads((ROOT/'vscode-extension/generated/library-metadata.json').read_text(encoding='utf8'))
        self.assertTrue(set(baseline)<=set(metadata['roots']['calc']['children']))
        self.assertEqual(metadata['deprecatedModules']['math']['canonicalName'],'calc')
        self.assertTrue('avaliar' in metadata['roots']['calc']['children'])

if __name__=='__main__':unittest.main(verbosity=2)
