"""Real JLScript Core/library contracts; every filesystem operation is isolated."""
import os
from pathlib import Path
import subprocess
import unittest
import uuid

ROOT = Path(__file__).resolve().parents[3]
JLS = Path(os.environ.get('JLS_EXECUTABLE', ROOT / 'build/jls.exe'))

class OfficialContracts(unittest.TestCase):
    def setUp(self):
        self.work=ROOT/'artifacts'/'official-contracts'/uuid.uuid4().hex
        self.work.mkdir(parents=True)
        self.env=os.environ|{'JLS_NO_UPDATE_CHECK':'1','JLS_CONFIG_PATH':str(self.work/'config')}

    def run_jls(self, source, *args, success=True, stdin_text=None):
        script=self.work/'program.jls'
        script.write_text(source,encoding='utf8')
        run=subprocess.run([str(JLS),'--no-color','run',str(script),'--',*args],cwd=self.work,env=self.env,
                           text=True,encoding='utf8',capture_output=True,input=stdin_text,timeout=20)
        output=run.stdout+run.stderr
        if success:self.assertEqual(run.returncode,0,output)
        else:self.assertNotEqual(run.returncode,0,output)
        return output

    def test_core_aliases_and_reduction(self):
        output=self.run_jls('''va values=[1,2,3]
mostrar(values.tem(2))
va copy=values.clonar()
copy.adicionar(4)
mostrar(values.tamanho())
mostrar(copy.tamanho())
mostrar(values.reduzir(func(a,b){ retorne a+b }))
mostrar(values.reduce(func(a,b){ return a+b },10))
mostrar("Olá mundo".indice("mundo"))
va obj={nome:"Lucas"}
mostrar(obj["nome"])
mostrar(obj.clonar().nome)
mostrar([].todos(func(x){retorne false}))
''')
        self.assertEqual(output.splitlines(),['true','3','4','6','16','4','Lucas','Lucas','true'])
        self.assertIn('ListValueError',self.run_jls('mostrar([].reduzir(func(a,b){retorne a+b}))',success=False))

    def test_json_format_validation_and_paths(self):
        output=self.run_jls('''import #json
va data=json.ler("{\\\"z\\\":1,\\\"a\\\":{\\\"nome\\\":\\\"Lucas\\\"}}")
mostrar(json.texto(data,{ordenarChaves:true}))
mostrar(json.obter(data,"a.nome"))
json.definir(data,"a.nome","Ana")
mostrar(json.tem(data,"a.nome"))
mostrar(json.remover(data,"a.nome"))
mostrar(json.tem(data,"a.nome"))
mostrar(json.valido("{bad}"))
mostrar(json.validate("{}"))
va validation=json.validar("{\\n \\\"nome\\\": }")
mostrar(validation.valido)
mostrar(validation.linha)
mostrar(validation.coluna > 0)
mostrar(json.minificar(json.formatar({a:[],b:{}})))
''')
        self.assertEqual(output.splitlines(),['{"a":{"nome":"Lucas"},"z":1}','Lucas','true','true','false','false','true','false','2','true','{"a":[],"b":{}}'])

    def test_json_errors_are_not_silenced(self):
        self.assertIn('linha 2',self.run_jls('import #json\njson.ler("{\\n bad}")',success=False))
        self.assertIn('indentacao',self.run_jls('import #json\njson.texto({},{indentacao:1.5})',success=False))
        self.assertIn('JSON',self.run_jls('import #json\njson.texto(func(){retorne 1})',success=False))

    def test_filesystem_real_files_paths_and_json_composition(self):
        output=self.run_jls('''import [#fs,#json]
fs.criarPasta("dados/sub",{recursivo:true})
mostrar(fs.ePasta("dados"))
mostrar(fs.existe("dados"))
fs.escrever("dados/config.json",json.texto({nome:"Lucas"},{formatado:true}))
mostrar(json.ler(fs.ler("dados/config.json")).nome)
fs.adicionar("dados/log.txt","A")
fs.adicionar("dados/log.txt","B")
fs.copiar("dados/log.txt","dados/copia.txt")
fs.mover("dados/copia.txt","dados/movido.txt")
fs.renomear("dados/movido.txt","final.txt")
mostrar(fs.ler("dados/final.txt"))
mostrar(fs.listar("dados",{extensao:".json"}).tamanho())
mostrar(fs.glob("dados/**/*.json").tamanho())
mostrar(fs.buscar("dados","*.txt").tamanho())
mostrar(fs.info("dados/config.json").eArquivo)
mostrar(fs.pasta("dados/config.json"))
mostrar(fs.nome("dados/config.json"))
mostrar(fs.extensao("dados/config.json"))
mostrar(fs.relativo("dados","dados/sub"))
mostrar(fs.removerPasta("dados",{recursivo:true}))
mostrar(fs.existe("dados"))
''')
        lines=output.splitlines()
        self.assertEqual(lines[:9],['true','true','Lucas','AB','1','1','2','true','dados'])
        self.assertEqual(lines[9:],['config.json','.json','sub','true','false'])
        self.assertFalse((self.work/'dados').exists())

    def test_recursive_deletion_is_explicit_and_root_is_protected(self):
        output=self.run_jls('import #fs\nfs.criarPasta("preservar")\nfs.escrever("preservar/data.txt","KEEP")\nfs.removerPasta("preservar")',success=False)
        self.assertIn('fs.removerPasta',output)
        self.assertEqual((self.work/'preservar/data.txt').read_text(),'KEEP')
        output=self.run_jls('import #fs\nfs.removerPasta(".",{recursivo:true})',success=False)
        self.assertIn('FilePathError',output)
        self.assertEqual((self.work/'preservar/data.txt').read_text(),'KEEP')

    def test_structured_cli_async_context_aliases_and_defaults(self):
        source='''import [#cli,#fs,#json]
va app=cli.criar({nome:"mensagens",versao:"1.0.0",descricao:"CLI real"})
va command=app.comando({nome:"enviar",descricao:"Envia",aliases:["send","msg"]})
command.arg("numero",{obrigatorio:true,tipo:"texto"})
command.opcao("--arquivo",{alias:"-a",tipo:"texto",valorPadrao:"config.json"})
command.opcao("--vezes",{tipo:"int",valorPadrao:1})
command.flag("--forcar",{alias:"-f"})
fluxo func identity(value){retorne value}
command.executar(fluxo func(ctx){
    va numero=aguarda identity(ctx.args.numero)
    mostrar(ctx.comando)
    mostrar(numero)
    mostrar(ctx.opcoes.vezes)
    mostrar(ctx.flags.forcar)
    va config=json.ler(fs.ler(ctx.opcoes.arquivo))
    mostrar(config.nome)
})
app.iniciar()
'''
        (self.work/'config.json').write_text('{"nome":"Lucas"}')
        self.assertEqual(self.run_jls(source,'send','5561999999999','-f','--vezes=2').splitlines(),['enviar','5561999999999','2','true','Lucas'])
        absent=self.run_jls(source,'enviar',success=False)
        self.assertIn('Argumento obrigatorio ausente',absent)
        self.assertIn('numero',absent)
        self.assertIn('mensagens enviar',absent)
        self.assertIn('valor invalido',self.run_jls(source,'enviar','55','--vezes=2garbage',success=False))
        help=self.run_jls(source,'--help')
        self.assertIn('--arquivo',help);self.assertIn('<numero>',help)

    def test_cli_output_loading_progress_and_no_process_api(self):
        output=self.run_jls('''import #cli
cli.escrever("WRITE")
mostrar(cli.cor("COLOR","roxo"))
va loading=cli.loading("LOADING")
loading.iniciar()
loading.atualizar("UPDATE")
loading.sucesso("DONE")
va progress=cli.progresso(100)
progress.atualizar(20)
progress.incrementar(10)
progress.finalizar()
cli.tabela([{nome:"Lucas",idade:20}])
''')
        for expected in ['WRITE','COLOR','DONE','20%','30%','100%','Lucas']:self.assertIn(expected,output)
        self.assertNotIn('\x1b',output)
        self.assertIn('executar',self.run_jls('import #cli\ncli.executar("git")',success=False))

    @unittest.skipUnless(os.name=='nt','Native Windows directory notifications')
    def test_filesystem_watch_real_create_rename_remove_pause_resume(self):
        output=self.run_jls('''import #fs
fs.criarPasta("watched")
va found={criado:false,alterado:false,renomeado:false,removido:false}
va events=[]
va watcher=fs.observar("watched",func(event){
    found.definir(event.tipo,true)
    events.adicionar(event.tipo)
})
func waitFor(name){
    va attempts=0
    enquanto(!found.obter(name) && attempts < 40){esperar(25 ms) attempts++}
}
fs.escrever("watched/a.txt","A")
waitFor("criado")
fs.adicionar("watched/a.txt","B")
waitFor("alterado")
fs.renomear("watched/a.txt","b.txt")
waitFor("renomeado")
fs.remover("watched/b.txt")
waitFor("removido")
mostrar(found.criado)
mostrar(found.alterado)
mostrar(found.renomeado)
mostrar(found.removido)
watcher.pausar()
va count=events.tamanho()
fs.escrever("watched/paused.txt","PAUSED")
esperar(100 ms)
mostrar(events.tamanho()==count)
watcher.continuar()
found.criado=false
fs.escrever("watched/resumed.txt","RESUMED")
waitFor("criado")
mostrar(found.criado)
watcher.parar()
''')
        self.assertEqual(output.splitlines(),['true']*6)

    def test_whatsapp_local_transport_async_events_and_integration(self):
        from whatsapp_bridge_fixture import Bridge,TOKEN
        with Bridge() as bridge:
            self.env.update(JLS_WHATSAPP_URL=bridge.url,JLS_WHATSAPP_TOKEN=TOKEN)
            output=self.run_jls('''import [#whatsapp,#cli,#json,#fs]
fs.escrever("config.json",json.texto({numero:"5511999999999",mensagem:"Olá"}))
va app=cli.criar({nome:"mensagens",versao:"1.0.0"})
va command=app.comando("enviar","envia uma mensagem")
command.executar(fluxo func(ctx) {
    va config=json.ler(fs.ler("config.json"))
    va zap=whatsapp.cliente({autenticacao:"local",sessao:"teste"})
    va received={value:false}
    zap.qr(func(code){mostrar(code)})
    zap.mensagem(fluxo func(msg){
        mostrar(msg.texto)
        va reply=aguarda msg.responder("Pong")
        mostrar(reply.id)
        va bytes=aguarda msg.baixar()
        mostrar(bytes.toHex())
        received.value=true
    })
    aguarda zap.conectar()
    mostrar(zap.conectado())
    va sent=aguarda zap.enviarMensagem(config.numero,config.mensagem)
    mostrar(sent.id)
    va contact=aguarda zap.contato(config.numero)
    mostrar(contact.nome)
    mostrar(aguarda contact.bloquear())
    va group=aguarda zap.grupo("123456789@g.us")
    mostrar(group.nome)
    mostrar(aguarda group.adicionar(config.numero))
    va tries=0
    enquanto (!received.value && tries<100) { esperar(10 ms); tries=tries+1 }
    mostrar(received.value)
    aguarda zap.parar()
    mostrar(zap.conectado())
    cli.sucesso("INTEGRADO")
})
app.iniciar(["enviar"])
''')
            for expected in ['true','Lucas','Grupo','sent','!ping','controlled-qr','010203','INTEGRADO']:
                self.assertIn(expected,output)
            self.assertIn('false',output)
            self.assertTrue(any(c['method']=='reply' for c in bridge.calls))
            self.assertTrue(any(c['method']=='stop' for c in bridge.calls))

    def test_whatsapp_numbers_config_and_rejected_auth(self):
        from whatsapp_bridge_fixture import Bridge,TOKEN
        self.assertEqual(self.run_jls('''import #whatsapp
mostrar(whatsapp.normalizarNumero("+55 (11) 99999-9999"))
mostrar(whatsapp.numeroValido("abc"))
mostrar(whatsapp.isValidNumber("5511999999999"))
''').splitlines(),['5511999999999','false','true'])
        with Bridge() as bridge:
            self.env.update(JLS_WHATSAPP_URL=bridge.url,JLS_WHATSAPP_TOKEN=TOKEN)
            self.assertIn('telefone',self.run_jls('''import #whatsapp
va zap=whatsapp.cliente({})
zap.enviarMensagem("abc","oi")
''',success=False))
            self.assertEqual(len(bridge.calls),0)
            self.env['JLS_WHATSAPP_TOKEN']='invalid-but-long-enough-token'
            self.assertIn('Token invalido',self.run_jls('''import #whatsapp
fluxo func main() {
va zap=whatsapp.cliente({})
aguarda zap.conectar()
}
main()
''',success=False))
            self.assertEqual(len(bridge.calls),0)

    def test_whatsapp_authentication_callback_arrives_before_rejection(self):
        from whatsapp_bridge_fixture import Bridge,TOKEN
        with Bridge() as bridge:
            self.env.update(JLS_WHATSAPP_URL=bridge.url,JLS_WHATSAPP_TOKEN=TOKEN)
            output=self.run_jls('''import #whatsapp
va zap=whatsapp.cliente({sessao:"auth-failure"})
zap.falhaAutenticacao(func(motivo){mostrar(motivo)})
fluxo func iniciar(){
    tenta { aguarda zap.conectar() } pegar(falha) {
        mostrar(falha.mensagem)
        mostrar(zap.estado())
    }
}
iniciar()
''')
            self.assertEqual(output.splitlines(),['AUTH_EVENT','AUTH_REJECTED','falha_autenticacao'])

    def test_cli_reads_real_input_and_preserves_password(self):
        output=self.run_jls('''import #cli
mostrar(cli.perguntar("Nome? "))
mostrar(cli.confirmar("Continuar?"))
mostrar(cli.selecionar("Cor?",["azul","verde"]))
mostrar(cli.selecionarVarios("Itens?",["A","B","C"]).juntar(","))
mostrar(cli.senha("Senha? ").tamanho())
''',stdin_text='Lucas\nsim\n2\n1,3\nsegredo\n')
        for value in ['Lucas','true','verde','A,C','Senha? 7']:
            self.assertIn(value,output)
        self.assertNotIn('segredo',output)

    def test_copy_requires_explicit_overwrite_and_preserves_destination(self):
        (self.work/'a.txt').write_text('new',encoding='utf8')
        (self.work/'b.txt').write_text('old',encoding='utf8')
        self.run_jls('import #fs\nfs.copiar("a.txt","b.txt")',success=False)
        self.assertEqual((self.work/'b.txt').read_text(encoding='utf8'),'old')
        self.assertEqual(self.run_jls('''import #fs
mostrar(fs.copy("a.txt","b.txt",{overwrite:true}))
mostrar(fs.ler("b.txt"))
''').splitlines(),['true','new'])

    def test_official_whatsapp_cli_example_against_controlled_transport(self):
        from whatsapp_bridge_fixture import Bridge,TOKEN
        script=(ROOT/'examples/libraries/whatsapp_cli.jls').read_text(encoding='utf8')
        (self.work/'config.json').write_text('{"numero":"5511999999999","mensagem":"Ola","clientes":[{"numero":"5511999999999","ativo":true},{"numero":"5511888888888","ativo":false}]}',encoding='utf8')
        self.assertEqual(self.run_jls(script,'link','config.json').strip(),'https://wa.me/5511999999999?text=Ola')
        with Bridge() as bridge:
            self.env.update(JLS_WHATSAPP_URL=bridge.url,JLS_WHATSAPP_TOKEN=TOKEN)
            self.assertIn('Mensagem aceita. ID: sent',self.run_jls(script,'enviar','config.json'))
            self.assertEqual([call['args'] for call in bridge.calls if call['method']=='sendMessage'],[['5511999999999','Ola']])
            self.assertTrue(any(call['method']=='stop' for call in bridge.calls))

if __name__=='__main__':unittest.main()

