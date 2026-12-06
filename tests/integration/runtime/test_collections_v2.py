"""Collections V2 contracts through the actual parser, interpreter and Flow."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get('JLS_TEST_EXE', ROOT / 'build/jls.exe'))


class CollectionsV2(unittest.TestCase):
    def test_zero_based_bounds_and_batch_atomicity(self):
        self.check('''va a=[10,20,30]
mostrar(a[0]);mostrar(a.pegar(0));mostrar(a.fatiar(1,3))
func attempt(f){try{f()}catch(e){mostrar(e.code)}mostrar(a)}
attempt(func(){a[-1]})
attempt(func(){a.pegar(0.5)})
attempt(func(){a.definir(3,99)})
attempt(func(){a.removerEm(0,3)})
attempt(func(){a.inserir(-1,99)})
attempt(func(){a.substituirEm(0,0.5,99)})
attempt(func(){a.atualizarEm([[0,99],[1.5,88]])})
attempt(func(){a.atualizarEm([[0,99],[3,88]])})
a.inserir(a.tamanho(),40,50);mostrar(a)
a.removerEm(0,2,4,2);mostrar(a)
a.definir(0,99);mostrar(a)''', ['10','10','[20, 30]']+['JL013','[10, 20, 30]']*8+['[10, 20, 30, 40, 50]','[20, 40]','[99, 40]'])

    def test_mixed_types_duplicates_empty_and_shared_references(self):
        self.check('''va child={n:1};va nested=[1];va a=[]
a.adicionar(10,10,"10",null,true,nested,child)
mostrar(a.remover(10,10,"missing"));mostrar(a.tamanho())
a.adicionarInicio("a","b");a.inserir(a.tamanho(),"end1","end2")
child.n=2;nested.adicionar(2)
mostrar(a[0]);mostrar(a[1]);mostrar(a[5]);mostrar(a[6].n)
mostrar(a[7]);mostrar(a[8]);mostrar(a.removerTodos(10))
va empty=[];mostrar(empty.remover(1,2));mostrar(empty.removerTodos(1))
empty.inserir(0,7,8);mostrar(empty.substituirEm(0,99,9,10));mostrar(empty)
empty.atualizarEm([[0,11],[0,12]]);mostrar(empty)''', ['true','5','a','b','[1, 2]','2','end1','end2','0','false','0','[7, 8]','[9, 10]','[12, 10]'])

    def check(self, code, expected):
        with tempfile.TemporaryDirectory(prefix='jls-collections-v2-') as directory:
            path = Path(directory)/'app.jls'
            path.write_text(code, encoding='utf8')
            result = subprocess.run([str(EXE), '--no-color', 'run', str(path)],
                                    cwd=directory, capture_output=True, text=True,
                                    encoding='utf8', timeout=15,
                                    env=os.environ | {'JLS_NO_UPDATE_CHECK':'1'})
            self.assertEqual(result.returncode, 0, result.stdout+result.stderr)
            self.assertEqual(result.stdout.splitlines(), expected, result.stderr)

    def test_six_acceptance_programs(self):
        self.check('''va a=[10,20,30];a.adicionar(40,50,60);a.remover(10,30);mostrar(a)
va b=[10,40];b.inserir(1,20,30);mostrar(b)
va c=[10,20,30,40,50];c.substituirEm(1,2,200,300,400);mostrar(c)
va d=[10,20,30,40,50];d.removerEm(0,2,4);mostrar(d)
va e=[10,20,30,40];e.atualizarEm([[0,100],[2,300]]);mostrar(e)
va f=[5,10,15];va g=f
 >> adicionar(20,25)
 >> filtrar(func(n){retorne n>=10})
 >> ordenar()
mostrar(g);mostrar(f)''', ['[20, 40, 50, 60]', '[10, 20, 30, 40]', '[10, 200, 300, 400, 40, 50]', '[20, 40]', '[100, 20, 300, 40]', '[10, 15, 20, 25]', '[5, 10, 15, 20, 25]'])

    def test_add_mixed_nested_and_shared_references(self):
        self.check('''va a=[];va o={value:1};a.append(1,"texto",false,null,[2,3],o)
o.value=9;mostrar(a);mostrar(a.prepend(-1,0));a.insert(a.length(),"fim",10);mostrar(a)
va b=[1];b.extend([2,3]);mostrar(b)''', ['[1, texto, false, null, [2, 3], {"value":9}]','null', '[-1, 0, 1, texto, false, null, [2, 3], {"value":9}, fim, 10]', '[1, 2, 3]'])

    def test_removal_value_order_and_duplicates(self):
        self.check('''va a=[10,20,10,30];mostrar(a.remover(10));mostrar(a)
mostrar(a.remove(99,10,10));mostrar(a);mostrar(a.remove(88,99))
va b=[0,1,2,3,4];mostrar(b.removeAt(4,0,2,2));mostrar(b)
va c=[1,1,2,1];mostrar(c.removerTodos(1));mostrar(c)''', ['true','[20, 10, 30]','true','[20, 30]','false','null','[1, 3]','3','[2]'])

    def test_splice_forms_and_return_reference(self):
        self.check('''va a=[1,2,3,4];mostrar(a.splice(1,2,8));mostrar(a)
mostrar(a.substituirEm(1,0,9,10));mostrar(a)
mostrar(a.splice(2,999));mostrar(a)
mostrar(a.splice(a.length(),0,20,30));mostrar(a)
va o={n:1};va b=[o];va removed=b.splice(0,1);o.n=7;mostrar(removed)
mostrar([].splice(0,0))''', ['[2, 3]','[1, 8, 4]','[]','[1, 9, 10, 8, 4]','[10, 8, 4]','[1, 9]','[]','[1, 9, 20, 30]','[{"n":7}]','[]'])

    def test_update_last_wins_and_no_copy_of_members(self):
        self.check('''va a=[1,2,3];mostrar(a.updateAt([[0,10],[0,20],[2,30]]));mostrar(a)
va o={n:1};a.updateAt([[1,o]]);o.n=9;mostrar(a)
mostrar(a.atualizarEm([]));mostrar(a)''', ['null','[20, 2, 30]','[20, {"n":9}, 30]','null','[20, {"n":9}, 30]'])

    def test_atomic_failures_and_cycles(self):
        self.check('''va a=[1,2,3];func attempt(f){try{f()}catch(e){mostrar("rejeitado")}mostrar(a)}
attempt(func(){a.removeAt(0,9)})
attempt(func(){a.insert(1,9,a)})
attempt(func(){a.splice(1,2,9,a)})
attempt(func(){a.updateAt([[0,9],[3,20]])})
attempt(func(){a.updateAt([[0,9],[1]])})
attempt(func(){a.updateAt([[0,9],[1,a]])})
attempt(func(){a.splice(-1,2)})
attempt(func(){a.splice(0,-1)})
attempt(func(){a.updateAt([["1",9]])})''', ['rejeitado','[1, 2, 3]']*9)

    def test_objects_multi_update_remove_and_copy_contracts(self):
        self.check('''va o={nome:"Lucas",idade:19};va alias=o
o.atualizar({nome:"Lucas Silva",idade:20,ativo:true});mostrar(alias)
mostrar(o.remover("idade","ativo","missing","idade"));mostrar(o)
va c=o.copy();c.update({nome:"Copia"});mostrar(o.nome);mostrar(c.nome)
mostrar(o.merge({cidade:"Brasilia"}));mostrar(alias.cidade)
o.deepMerge({nested:{n:1}});o.deepMerge({nested:{m:2}});mostrar(o.nested)''', ['{"nome":"Lucas Silva","idade":20,"ativo":true}','true','{"nome":"Lucas Silva"}','Lucas Silva','Copia','{"nome":"Lucas Silva","cidade":"Brasilia"}','Brasilia','{"n":1,"m":2}'])

    def test_object_atomic_errors_and_freeze(self):
        self.check('''va o={a:1,b:2};try{o.remove("a",3)}catch(e){mostrar("rejeitado")}mostrar(o)
try{o.update({c:3,self:o})}catch(e){mostrar("rejeitado")}mostrar(o)
o.freeze()
try{o.update({a:7,c:3})}catch(e){mostrar("congelado")}mostrar(o)
try{o.remove("a","b")}catch(e){mostrar("congelado")}mostrar(o)
va copy=o.copy();copy.update({a:9});mostrar(copy.a);mostrar(o.a)''', ['rejeitado','{"a":1,"b":2}','rejeitado','{"a":1,"b":2}','congelado','{"a":1,"b":2}','congelado','{"a":1,"b":2}','9','1'])

    def test_pipeline_reuses_same_receiver_and_does_not_change_normal_return(self):
        self.check('''va a=[1,2,3];va b=a
 >> substituirEm(1,1,9,10)
 >> atualizarEm([[0,5]])
 >> adicionar(20)
b.append(30);mostrar(a);mostrar(b)
mostrar(a.splice(0,1));mostrar(a)
va o={a:1,b:2};va p=o
 >> remover("a","b")
 >> atualizar({c:3});p.d=4;mostrar(o)
va calls=0;func once(v){calls=calls+1;return v}
mostrar([1,2] >> adicionar(once(3),once(4)));mostrar(calls)''', ['[5, 9, 10, 3, 20, 30]','[5, 9, 10, 3, 20, 30]','[5]','[9, 10, 3, 20, 30]','{"c":3,"d":4}','[1, 2, 3, 4]','2'])

    def test_aliases_and_flat_map(self):
        self.check('''va a=[1,2,3];mostrar(a.removerUltimo());mostrar(a.removerPrimeiro());mostrar(a)
mostrar([1,2,3].mapearAchatar(func(n){return [n,n*2]}))
mostrar([1,2].flatMap(func(n){return n+1}))
mostrar([1,2,3] >> mapearAchatar(func(n){return [n,n]}))''', ['3','1','[2]','[1, 2, 2, 4, 3, 6]','[2, 3]','[1, 1, 2, 2, 3, 3]'])


if __name__ == '__main__':
    unittest.main(verbosity=2)
