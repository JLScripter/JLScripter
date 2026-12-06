"""Calc V2: real interpreter, exact identities, domains and numerical residuals."""
import json
import math
import os
import random
from fractions import Fraction
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get('JLS_TEST_EXE', ROOT / ('build/jls.exe' if os.name == 'nt' else 'build/jls')))


class CalcV2(unittest.TestCase):
    def test_seeded_exact_properties_against_independent_rationals(self):
        generator=random.Random(0xCA1C)
        statements=[]
        for _ in range(24):
            a=Fraction(generator.randint(-100000,100000),generator.randint(1,10000))
            b=Fraction(generator.choice([-1,1])*generator.randint(1,100000),generator.randint(1,10000))
            def literal(value):return f'calc.fracao("{value.numerator}","{value.denominator}")'
            for name,expected in [('somar',a+b),('subtrair',a-b),('multiplicar',a*b),('dividir',a/b)]:
                statements.append(f'mostrar(calc.subtrair(calc.{name}({literal(a)},{literal(b)}),{literal(expected)}))')
        self.program('\n'.join(statements),['0']*96)
    def test_extreme_scales_and_config_transaction(self):
        values=self.program('''va scale=calc.avaliar("1e308").real
mostrar(calc.probabilidade.normalAcumulada(scale,-scale,scale))
mostrar(calc.probabilidade.normalDensidade(0,0,scale)*scale)
va f=calc.financeiro.jurosCompostos({capital:calc.avaliar("1e400"),taxa:"0",periodos:0})
mostrar(f.exact);mostrar(calc.subtrair(f.amount,calc.avaliar("1e400")))
calc.limparCache();mostrar(calc.avaliar("x+1",{x:1}));mostrar(calc.avaliar("x+1",{x:5}))
calc.configurar({tokens:64})
try {calc.configurar({tokens:32,depth:0})} catch(e){mostrar(e.function)}
mostrar(calc.configurar().tokens)
calc.expressao("1+2");calc.configurar({tokens:2})
try {calc.expressao("1+2")} catch(e){mostrar(e.code)}''')
        self.assertAlmostEqual(float(values[0]),0.9772498680518208,delta=1e-7)
        self.assertAlmostEqual(float(values[1]),1/math.sqrt(2*math.pi),delta=1e-7)
        self.assertEqual(values[2:],['true','0','2','6','calc.configurar','64','JL-CALC-005'])
    def test_public_catalog_examples_execute(self):
        metadata=json.loads((ROOT/'vscode-extension/generated/library-metadata.json').read_text(encoding='utf8'))
        examples=set()
        def collect(node):
            if node.get('example') and node.get('version')=='2.0.0-dev':examples.add(node['example'])
            for child in node.get('children',{}).values():collect(child)
        collect(metadata['roots']['calc'])
        self.assertGreaterEqual(len(examples),85)
        for example in sorted(examples):
            with self.subTest(example=example):self.program('mostrar('+example+')')
    def test_modular_complex_constants_units_and_cache(self):
        self.program('''mostrar(calc.moduloInteiro(-5,3));mostrar(calc.potenciaModular(2,100,1009));mostrar(calc.inversoModular(3,11))
mostrar(calc.congruente(-1,10,11));mostrar(calc.fibonacci(100))
mostrar(calc.polar(calc.complexo(3,4)).magnitude)
mostrar(calc.modulo(calc.subtrair(calc.expComplexa(calc.logComplexo(calc.complexo(3,4))),calc.complexo(3,4)))<0.000000001)
mostrar(calc.modulo(calc.dePolar(2,0)))
mostrar(calc.constante("c").value);mostrar(calc.constante("h").exact);mostrar(calc.constante("PI").exact)
mostrar(calc.unidades.converter(2,"kW","W"));mostrar(calc.unidades.converter(2,"kHz","Hz"))
mostrar(calc.unidades.converter(180,"deg","turn"));mostrar(calc.unidades.converter(180,"deg","rad").exact)
calc.limparCache();calc.avaliar("x+1",{x:1});calc.avaliar("x+1",{x:5})
mostrar(calc.configurar().hits);mostrar(calc.configurar().misses)
calc.configurar({cacheEntries:0});mostrar(calc.configurar().cached)
calc.configurar({tokens:2})''',['1','164','4','true','354224848179261915075','5','true','2','299792458','true','false','2000','2000','0.5','false','1','1','0'])
        self.program('calc.configurar({tokens:2});calc.expressao("1+2")',error='JL-CALC-005')
        self.program('calc.configurar({integerBits:64});calc.inteiroGrande("18446744073709551616")',error='JL-CALC-005')
        self.program('calc.inversoModular(2,4)',error='JL-CALC-002')
        self.program('calc.potenciaModular(2,-1,7)',error='JL-CALC-002')
        self.program('calc.logComplexo(calc.complexo(0,0))',error='JL-CALC-002')
    def test_finance_exact_cashflows_and_amortization(self):
        values=self.program('''va f=calc.financeiro.valorFuturo({capital:"100",taxa:"0.1",periodos:2})
mostrar(f);mostrar(f.exact)
mostrar(calc.finance.presentValue({amount:f,rate:"0.1",periods:2}))
mostrar(calc.financeiro.jurosSimples({capital:"100",taxa:"0.1",periodos:2}))
mostrar(calc.financeiro.vpl([-100,110],"0.1"))
mostrar(calc.financeiro.tir([-100,110,0]).rate)
para(va mode=0;mode<2;mode++){
va s=calc.financeiro.price({capital:"1200",taxa:"0.01",periodos:12})
se(mode==1){s=calc.financeiro.sac({capital:"1200",taxa:"0.01",periodos:12})}
va amort=calc.decimal("0")
para(va i=0;i<s.rows.tamanho();i++){amort=calc.somar(amort,s.rows[i].amortization)}
mostrar(amort);mostrar(s.balance);mostrar(s.rows.tamanho());mostrar(calc.subtrair(s.totalPayments,s.totalInterest))
}
mostrar(calc.financeiro.price({capital:"100",taxa:"0",periodos:3}).rows[2].payment)''')
        self.assertEqual(values[:5],['121','true','100','120','0'])
        self.assertAlmostEqual(float(values[5]),0.1,delta=1e-8)
        self.assertEqual(values[6:],['1200','0','12','1200']*2+['33.34'])
        self.program('calc.financeiro.valorFuturo({capital:100,taxa:0.1,periodos:2})',error='JL-CALC-003')
        self.program('calc.financeiro.tir([-100,200,-50])',error='JL-CALC-004')
        self.program('calc.financeiro.price({capital:"1.001",taxa:"0",periodos:3})',error='JL-CALC-002')

    def test_statistics_probability_and_reproducible_samples(self):
        values=self.program('''va s=calc.estatistica
mostrar(s.percentil([40,10,30,20],25));mostrar(s.quartis([10,20,30,40]).median)
va r=s.regressaoPolinomial([-2,-1,0,1,2],[9,2,1,6,17],2)
mostrar(r.coefficients);mostrar(r.center);mostrar(r.scale);mostrar(r.rSquared)
va ci=s.intervaloMediaNormal([10,10,10,10],2)
mostrar(ci.lower);mostrar(ci.upper)
va p=calc.probabilidade
mostrar(p.normalQuantil(0.975));mostrar(p.binomialAcumulada(5,2,0.5));mostrar(p.poissonAcumulada(0,2))
mostrar(p.exponencialAcumulada(1,2));mostrar(p.uniformeDensidade(2,0,4));mostrar(p.uniformeAcumulada(1,0,4))
va a=p.amostrarNormal(0,1,5,42);va b=p.normalSamples(0,1,5,42)
para(va i=0;i<5;i++){mostrar(a[i]==b[i])}
mostrar(p.amostrarNormal(0,1,0,42).tamanho())''')
        self.assertEqual(values[:2],['17.5','25'])
        for a,b in zip(json.loads(values[2]),[1,4,12]):self.assertAlmostEqual(a,b,delta=1e-8)
        self.assertAlmostEqual(float(values[3]),0,delta=1e-12)
        self.assertEqual(values[4:6],['2','1'])
        for index,target in [(6,8.04003601546),(7,11.95996398454),(8,1.95996398454),(9,.5),(10,math.exp(-2)),(11,1-math.exp(-2)),(12,.25),(13,.25)]:
            self.assertAlmostEqual(float(values[index]),target,delta=1e-5)
        self.assertEqual(values[14:],['true']*5+['0'])
        self.program('calc.probabilidade.normalQuantil(1)',error='JL-CALC-002')
        self.program('calc.estatistica.regressaoPolinomial([1,1,1],[2,3,4],1)',error='JL-CALC-002')
        self.program('calc.estatistica.percentil([],50)',error='JL-CALC-003')

    def test_interval_roots_optimization_and_integration_options(self):
        values=self.program('''va root=calc.raizNumerica("cos(x)-x","x",{inicio:0,fim:1})
mostrar(root.point);mostrar(root.converged);mostrar(root.exact)
va minimum=calc.otimizar.minimo("(x-3)^2+2","x",{inicio:-10,fim:10})
mostrar(minimum.point);mostrar(minimum.value);mostrar(minimum.global)
va maximum=calc.optimize.maximum("-(x-2)^2+5","x",{start:-4,end:8})
mostrar(maximum.point);mostrar(maximum.value)
mostrar(calc.integralNumerica("x^2","x",0,3,{absoluteTolerance:0.000000001,relativeTolerance:0.000000001}))''')
        self.assertAlmostEqual(float(values[0]),0.7390851332151607,delta=1e-8)
        self.assertEqual(values[1:3],['true','false'])
        for index,want in [(3,3),(4,2),(6,2),(7,5),(8,9)]:self.assertAlmostEqual(float(values[index]),want,delta=1e-6)
        self.assertEqual(values[5],'false')
        self.program('calc.raizNumerica("x^2+1","x",{inicio:-1,fim:1})',error='JL-CALC-002')
        self.program('calc.raizNumerica("cos(x)-x","x",{inicio:0,fim:1,iterations:1})',error='JL-CALC-006')
        self.program('calc.integralNumerica("sin(x^2)","x",0,10,{maxEvaluations:16})',error='JL-CALC-006')

    def test_exact_linear_system_rank_lu_and_inverse(self):
        self.program('''va r=calc.algebraLinear.resolver([[2,1],[1,-1]],[7,-1])
mostrar(r.solution);mostrar(r.status);mostrar(r.exact)
va i=calc.linearAlgebra.solve([[1,1],[2,2]],[2,4])
mostrar(i.status);mostrar(i.particular);mostrar(i.nullspace)
mostrar(calc.algebraLinear.resolver([[1,1],[2,2]],[2,5]).status)
mostrar(calc.algebraLinear.posto([[1,2],[2,4]]))
mostrar(calc.algebraLinear.determinante([[4,2],[3,1]]))
va inverse=calc.algebraLinear.inversa([[4,2],[3,1]])
mostrar(calc.algebraLinear.multiplicar([[4,2],[3,1]],inverse))
va f=calc.algebraLinear.lu([[0,2],[1,3]])
mostrar(f.permutation);mostrar(calc.algebraLinear.multiplicar(f.L,f.U))''',
                     ['[2, 3]','unique','true','infinite','[2, 0]','[[-1, 1]]','inconsistent','1','-2','[[1, 0], [0, 1]]','[1, 0]','[[1, 3], [0, 2]]'])
        self.program('calc.algebraLinear.inversa([[1,2],[2,4]])',error='JL-CALC-002')
        self.program('calc.algebraLinear.resolver([[1,2],[3]],[1,2])',error='JL-CALC-002')
        self.program('calc.algebraLinear.resolver([[0.1]],[1])',error='JL-CALC-003')

    def test_qr_and_cholesky_reconstruction(self):
        values=self.program('''va a=[[1,2],[3,4],[5,6]]
va qr=calc.algebraLinear.qr(a)
mostrar(qr.exact);mostrar(qr.fullColumnRank)
va reconstructed=calc.multiplicar(qr.Q,qr.R)
va orthogonal=calc.multiplicar(calc.transposta(qr.Q),qr.Q)
mostrar(reconstructed);mostrar(orthogonal)
va c=calc.algebraLinear.cholesky([[4,2],[2,3]])
mostrar(calc.multiplicar(c.L,calc.transposta(c.L)))
mostrar(calc.algebraLinear.norma([[3,4]]).real)''')
        self.assertEqual(values[:2],['false','true'])
        for actual,expected in zip([json.loads(x) for x in values[2:5]],[[[1,2],[3,4],[5,6]],[[1,0],[0,1]],[[4,2],[2,3]]]):
            for row,target in zip(actual,expected):
                for a,b in zip(row,target):self.assertAlmostEqual(a,b,delta=1e-5)
        self.assertEqual(values[5],'5')
        self.program('calc.algebraLinear.cholesky([[1,2],[2,1]])',error='JL-CALC-002')
    def test_higher_partial_derivatives_and_preserved_domains(self):
        values=self.program('''mostrar(calc.derivar("x^4","x",2))
mostrar(calc.derivar("x*y^2+3*x","x"))
mostrar(calc.avaliar(calc.derivar("x^0","x"),{x:0}))
mostrar(calc.avaliar(calc.derivar("asin(x)","x"),{x:0}))
mostrar(calc.avaliar(calc.derivar("x^x","x"),{x:2}).real)
mostrar(calc.avaliar("3+4*i"))
va d=calc.derivar("ln(x)","y")
mostrar(d.domain.tamanho());mostrar(calc.avaliar(d,{x:2}))''')
        self.assertEqual(values[:4],['12*x^2','y^2 + 3','0','1'])
        self.assertAlmostEqual(float(values[4]),4*(math.log(2)+1),delta=1e-5)
        self.assertEqual(values[5:],['3+4i','1','0'])
        self.program('calc.avaliar(calc.derivar("ln(x)","y"),{x:-1})',error='JL-CALC-002')
        self.program('calc.substituir(calc.derivar("ln(x)","y"),{x:0})',error='JL-CALC-002')
        self.program('calc.derivar("x^4","x",17)',error='JL-CALC-002')

    def test_symbolic_primitives_and_certified_limits(self):
        values=self.program('''va e=calc.integrar("sin(2*x+1)","x")
mostrar(calc.avaliar(calc.derivar(e,"x"),{x:0}).real)
mostrar(calc.avaliar(calc.derivar(calc.integrar("exp(3*x)","x"),"x"),{x:0}).real)
mostrar(calc.avaliar(calc.derivar(calc.integrar("1/x","x"),"x"),{x:2}).real)
mostrar(calc.limite("sin(x)/x","x",0))
mostrar(calc.limite("(1-cos(x))/x^2","x",0))
mostrar(calc.limite("1/x","x",0,{lado:"direita"}))
mostrar(calc.limite("1/x","x",0,{side:"left"}))
mostrar(calc.limite("(2*x^2+1)/(x^2+3)","x","infinito"))''')
        self.assertAlmostEqual(float(values[0]),math.sin(1),delta=1e-5)
        self.assertAlmostEqual(float(values[1]),1,delta=1e-5)
        self.assertAlmostEqual(float(values[2]),0.5,delta=1e-5)
        self.assertEqual(values[3:],['1','0.5','+infinity','-infinity','2'])
        self.program('calc.limite("1/x","x",0)',error='JL-CALC-002')
        self.program('calc.limite("sin(1/x)","x",0)',error='JL-CALC-004')
        self.program('calc.integrar("exp(x^2)","x")',error='JL-CALC-004')

    def test_polynomial_algebra_factor_collect_and_equivalence(self):
        self.program('''mostrar(calc.fracao(1,3))
mostrar(calc.simplificar("2*x+3*x-x"))
mostrar(calc.fatorar("x^2+5*x+6"))
mostrar(calc.equivalente(calc.fatorar("x^2+5*x+6"),"(x+2)*(x+3)"))
mostrar(calc.equivalente("(x+y)^2","x^2+2*x*y+y^2"))
mostrar(calc.equivalente("0","0*x"))
mostrar(calc.equivalente("x+y","x-y"))
mostrar(calc.variaveis("x*y+z+PI"))
mostrar(calc.equivalente(calc.coletar("x*y+x*z+2*x^2","x"),"2*x^2+x*(y+z)"))''',
                     ['1/3','4*x','(x + 2)*(x + 3)','true','true','true','false','[x, y, z]','true'])
        self.program('calc.simplificar("sqrt(x^2)")',error='JL-CALC-004')
        self.program('calc.equivalente("x/x","1")',error='JL-CALC-004')
        self.program('calc.fatorar("x*y+1")',error='JL-CALC-004')
        self.program('calc.expandir("(x+y+z)^64")',error='JL-CALC-005')

    def test_cubic_quartic_multiplicity_and_numeric_residuals(self):
        self.program('''va a=calc.equacao("x^3-6*x^2+11*x-6=0")
mostrar(a.solutions);mostrar(a.exact);mostrar(a.multiplicities)
va b=calc.equacao("(x-1)^4=0")
mostrar(b.solutions);mostrar(b.multiplicities);mostrar(b.type)
va c=calc.equacao("x^2+4=0")
mostrar(c.domain);mostrar(c.exact)''',['[1, 2, 3]','true','[1, 1, 1]','[1]','[4]','quartic','complex','false'])
        values=self.program('''va r=calc.equacao("x^3-x-1=0")
mostrar(r.converged);mostrar(r.exact)
para(va i=0;i<r.solutions.tamanho();i++){mostrar(calc.modulo(calc.avaliar("x^3-x-1",{x:r.solutions[i]})))}''')
        self.assertEqual(values[:2],['true','false'])
        self.assertTrue(all(float(x)<1e-7 for x in values[2:]),values)
        self.program('calc.equacao("x^3-x-1=0",{iterations:1})',error='JL-CALC-006')
    def program(self, code, expected=None, error=None):
        with tempfile.TemporaryDirectory(prefix='jls-calc-v2-') as directory:
            path = Path(directory) / 'app.jls'
            path.write_text('import #calc\n' + code, encoding='utf8')
            result = subprocess.run([str(EXE.resolve()), '--no-color', 'run', str(path)], cwd=directory,
                                    capture_output=True, text=True, encoding='utf8', timeout=30,
                                    env=os.environ | {'JLS_NO_UPDATE_CHECK': '1'})
            self.assertEqual(result.returncode, 1 if error else 0, result.stdout + result.stderr)
            if error: self.assertIn(error, result.stdout + result.stderr)
            if expected is not None: self.assertEqual(result.stdout.splitlines(), expected)
            return result.stdout.splitlines()

    def test_rational_cross_cancellation_before_resource_check(self):
        denominator = '1' + '0' * 3000
        previous = '9' * 3000
        self.program(f'''va a=calc.racional("1","{denominator}")
mostrar(calc.somar(a,a).exact)
va b=calc.racional("{previous}","{denominator}")
va c=calc.racional("{denominator}","{previous}")
mostrar(calc.multiplicar(b,c))
mostrar(calc.dividir(b,b))''', ['true', '1', '1'])
        self.program(f'''va a=calc.inteiroGrande("{denominator}")
mostrar(calc.subtrair(calc.avaliar("x+1",{{x:a}}),a))''',['1'])

    def test_certified_quadratic_rational_and_large_roots(self):
        self.program('''va a=calc.equacao("x^2-1/36=0")
mostrar(a.exact);mostrar(a.solutions)
va b=calc.equacao("x^2-1e400=0")
mostrar(b.exact);mostrar(b.solutions.tamanho())
mostrar(calc.avaliar("x^2-1e400",{x:b.solutions[0]}))''', ['true','[-1/6, 1/6]','true','2','0'])


if __name__ == '__main__': unittest.main(verbosity=2)
