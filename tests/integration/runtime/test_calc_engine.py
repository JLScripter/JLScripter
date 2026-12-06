"""Calc uses its own bounded grammar, exercised through the real JLS interpreter."""
import math
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get('JLS_TEST_EXE', ROOT / 'build/jls.exe'))


class CalcEngine(unittest.TestCase):
    def test_exact_approximate_and_numeric_domains(self):
        self.run_jls('''mostrar(calc.racional(-2,-4));mostrar(calc.racional(-2,-4).exact)
mostrar(calc.avaliar("sqrt(2)").exact)
mostrar(calc.decimal("0.125").exact)
mostrar(calc.bigInteger("9007199254740993"))''',['0.5','true','false','true','9007199254740993'])
        for code in [
            'calc.dividir(calc.decimal("1"),calc.decimal("0"))',
            'calc.dividir(calc.complexo(1,2),calc.complexo(0,0))',
            'calc.integralNumerica("1/x","x",-1,1)',
            'calc.probabilidade.normalDensidade(0,0,0)',
            'calc.financeiro.jurosCompostos({capital:-1,taxa:"0.1",periodos:2})',
            'calc.financeiro.jurosCompostos({capital:1,taxa:"-1",periodos:2})']:
            with self.subTest(code=code):self.run_jls(code,error='JL-CALC-002')

    def test_specified_named_calls_optional_arity_and_aliases(self):
        self.run_jls('''mostrar(calc.avaliar(expressao="2+3"))
mostrar(calc.evaluate(expressao="x+3",variaveis={x:4}))
mostrar(calc.decimal("0.1"))
mostrar(calc.add(b=calc.decimal("0.2"),a=calc.decimal("0.1")))
mostrar(calc.statistics.mean(dados=[1,2,3]))
mostrar(calc.units.convert(destino="m",origem="km",valor=2))
mostrar(calc.integralNumerica("x^2","x",0,3))
mostrar(calc.info().complete)
mostrar(calc.decimalAleatorio(1,1))''',['5','7','0.1','0.3','2','2000','9','false','1'])

    def run_jls(self, code, expected=None, error=None):
        with tempfile.TemporaryDirectory(prefix='jls-calc-') as directory:
            script = Path(directory) / 'app.jls'
            script.write_text('import #calc\n' + code, encoding='utf8')
            result = subprocess.run([str(EXE), '--no-color', 'run', str(script)],
                                    capture_output=True, text=True, encoding='utf8',
                                    cwd=directory, timeout=20,
                                    env=os.environ | {'JLS_NO_UPDATE_CHECK': '1'})
            output = result.stdout + result.stderr
            self.assertEqual(result.returncode, 1 if error else 0, output)
            if error:
                self.assertIn(error, output)
            if expected is not None:
                self.assertEqual(result.stdout.splitlines(), expected, output)
            return result.stdout.splitlines()

    def test_required_acceptance(self):
        self.run_jls('''mostrar(calc.avaliar("2 * (5 + 3)^2"))
mostrar(calc.simplificar("2*x + 3*x"))
va result=calc.equacao("x^2 - 5*x + 6 = 0")
mostrar(result)
mostrar(result.solutions)
mostrar(result.exact)
mostrar(result.type)
mostrar(result.status)
mostrar(calc.determinante([[4,2],[3,1]]))
mostrar(calc.mdc(48,18))
mostrar(calc.unidades.converter(5,"km","m"))
mostrar([10,20,30,40]
 >> calc.estatistica.media
 >> multiplicar(2))''',
                     ['128', '5*x', 'x = 2, x = 3', '[2, 3]', 'true', 'quadratic', 'solved', '-2', '6', '5000', '50'])

    def test_exact_decimal_rational_big_integer(self):
        self.run_jls('''va a=calc.decimal("0.1");va b=calc.decimal("0.2")
mostrar(calc.somar(a,b));mostrar(calc.somar(a,b).exact)
mostrar(calc.somar(calc.racional(1,3),calc.racional(1,6)))
mostrar(calc.multiplicar(calc.inteiroGrande("9007199254740993"),calc.inteiroGrande("9007199254740993")))
mostrar(calc.avaliar("1e-3 + .002"))
mostrar(calc.mdc(calc.inteiroGrande("123456789123456789000"),calc.inteiroGrande("123456789123456789")))''',
                     ['0.3', 'true', '0.5', '81129638414606699710187514626049', '0.003', '123456789123456789'])

    def test_precedence_and_factorial(self):
        self.run_jls('''mostrar(calc.avaliar("-2^2"));mostrar(calc.avaliar("2^3^2"))
mostrar(calc.avaliar("2^-2"));mostrar(calc.avaliar("5!"))
mostrar(calc.avaliar("(2+3)*4-10/2"))''', ['-4', '512', '0.25', '120', '15'])

    def test_legacy_sum_alias_is_distinct_from_add(self):
        self.run_jls('''mostrar(calc.sum([1,2,3]))
mostrar(calc.somaLista([1,2,3]))
mostrar(calc.add(2,3))
mostrar(calc.add(calc.decimal("0.1"),calc.decimal("0.2")))
import #math
mostrar(math.sum([1,2,3]))''', ['6','6','5','0.3','6'])

    def test_ast_substitution_isolated_and_structural(self):
        self.run_jls('''va x=99;va e=calc.expressao("x^2 + 2*x + 1")
mostrar(e.variaveis);mostrar(e.constant)
mostrar(calc.substituir(e,{x:3}));mostrar(x)
mostrar(calc.iguais("x+1","x + 1"));mostrar(calc.iguais("x+1","1+x"))
mostrar(calc.substituir("x+y",{x:2}))''', ['[x]', 'false', '16', '99', 'true', 'false', 'y + 2'])

    def test_polynomial_expansion_and_derivatives(self):
        self.run_jls('''mostrar(calc.expandir("(x+2)*(x+3)"))
mostrar(calc.derivar("x^3+2*x","x"))
mostrar(calc.integrar("3*x^2+2","x"))
mostrar(calc.limite("x^2+2*x+1","x",3))''', ['x^2 + 5*x + 6', '3*x^2 + 2', 'x^3 + 2*x', '16'])
        values = self.run_jls('''va d=calc.derivar("sin(x^2)","x")
mostrar(calc.avaliar(d,{x:2}).real)
mostrar(calc.integralNumerica("x^2","x",0,3))
mostrar(calc.integralNumerica("sin(x)","x",0,3.141592653589793))
mostrar(calc.integralNumerica("x^2","x",3,0))''')
        for actual, expected in zip(values, [4*math.cos(4), 9, 2, -9]):
            self.assertAlmostEqual(float(actual), expected, delta=1e-5)

    def test_equation_states(self):
        self.run_jls('''mostrar(calc.equacao("2*x+10=30"))
mostrar(calc.equacao("x=x").status)
mostrar(calc.equacao("x=x+1").status)
va z=calc.equacao("x^2+1=0");mostrar(z.domain);mostrar(z.exact)
mostrar(z.solutions.tamanho())
mostrar(calc.equacao("x^2-4*x+4=0").solutions)''',
                     ['x = 10', 'infinite_solutions', 'no_solution', 'complex', 'false', '2', '[2]'])

    def test_complex(self):
        values = self.run_jls('''va z=calc.complexo(3,4)
mostrar(calc.modulo(z));mostrar(calc.conjugado(z));mostrar(calc.multiplicar(z,z))
mostrar(calc.dividir(z,z).real);mostrar(z.exact)''')
        self.assertEqual(values, ['5', '3-4i', '-7+24i', '1', 'false'])

    def test_statistics_probability_finance(self):
        values = self.run_jls('''mostrar(calc.statistics.mean([10,20,30,40]))
mostrar(calc.estatistica.variancia([1,2,3]));mostrar(calc.estatistica.varianciaAmostral([1,2,3]))
mostrar(calc.estatistica.correlacao([1,2,3],[3,5,7]))
mostrar(calc.estatistica.regressaoLinear([1,2,3],[3,5,7]).slope)
mostrar(calc.probabilidade.combinacoes(5,2));mostrar(calc.probabilidade.permutacoes(5,2))
mostrar(calc.probabilidade.fatorial(20))
mostrar(calc.probabilidade.normalAcumulada(0,0,1))
mostrar(calc.probabilidade.binomial(5,2,0.5));mostrar(calc.probabilidade.poisson(0,2))
mostrar(calc.financeiro.jurosCompostos({capital:1000,taxa:"0.01",periodos:12}).montante)
mostrar(calc.finance.compoundInterest({principal:1000,rate:0.01,periods:12}).exact)''')
        self.assertEqual(values[:1], ['25'])
        for actual, expected in zip(values[1:5], [2/3, 1, 1, 2]):
            self.assertAlmostEqual(float(actual), expected, delta=1e-5)
        self.assertEqual(values[5:9], ['10', '20', '2432902008176640000', '0.5'])
        self.assertAlmostEqual(float(values[9]), 0.3125, delta=1e-6)
        self.assertAlmostEqual(float(values[10]), math.exp(-2), delta=1e-6)
        self.assertEqual(values[11:], ['1126.83', 'false'])

    def test_units_reversible_and_dimensions(self):
        self.run_jls('''mostrar(calc.units.convert(32,"F","C"))
mostrar(calc.unidades.converter(100,"C","F"))
mostrar(calc.units.convert(calc.units.convert(5,"km","m"),"m","km"))
mostrar(calc.units.convert(1,"kWh","J"))''', ['0', '212', '5', '3600000'])
        self.run_jls('calc.units.convert(1,"m","kg")', error='JL-CALC-002')
        self.run_jls('calc.units.convert(-1,"K","C")', error='JL-CALC-002')

    def test_number_theory(self):
        self.run_jls('''mostrar(calc.mmc(12,18));mostrar(calc.primo(1));mostrar(calc.primo(97))
mostrar(calc.fatores(360));mostrar(calc.gcd(0,0))''', ['36', 'false', 'true', '[2, 2, 2, 3, 3, 5]', '0'])

    def test_errors_and_resource_limits(self):
        cases = [('calc.avaliar("10/0")', 'JL-CALC-002'),
                 ('calc.avaliar("x+1")', 'JL-CALC-003'),
                 ('calc.avaliar("unknown(1)")', 'JL-CALC-001'),
                 ('calc.avaliar("1e+")', 'JL-CALC-001'),
                 ('calc.avaliar("1 + (2")', 'JL-CALC-001'),
                 ('calc.simplificar("x/x")', 'JL-CALC-004'),
                 ('calc.equacao("sin(x)=0")', 'JL-CALC-004'),
                 ('calc.decimal(0.1)', 'JL-CALC-003'),
                 ('calc.racional(1,0)', 'JL-CALC-002'),
                 ('calc.statistics.correlation([1,1],[2,3])', 'JL-CALC-002'),
                 ('calc.probability.combinations(1,2)', 'JL-CALC-002'),
                 ('calc.avaliar("' + '('*150 + '1' + ')'*150 + '")', 'JL-CALC-005'),
                 ('calc.avaliar("' + '+'.join(['1']*300) + '")', 'JL-CALC-005'),
                 ('calc.avaliar("2^999999")', 'JL-CALC-005')]
        for code, diagnostic in cases:
            with self.subTest(code=code[:100]):
                self.run_jls(code, error=diagnostic)


if __name__ == '__main__':
    unittest.main(verbosity=2)
