"""Native JLShell -> Python -> controlled HTTP model, real console and runtime."""
import base64
import json
import io
import os
from pathlib import Path
import subprocess
import sys
import threading
import unittest
from http.server import ThreadingHTTPServer
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[3]
sys.path[:0]=[str(ROOT),str(ROOT/"tests/integration/packages"),str(ROOT/"tests/helpers")]
import test_packages as packages
from test_confirmation_windows import PtyProcess
from cloud_fixture import mock_cloud_environment
from tests.ai.test_providers_v2 import Handler
from JLS_AI.core.settings import SettingsManager
from JLS_AI.core.provider_settings import ProviderConfig


class AgentHandler(Handler):
    def do_POST(self):
        raw=self.rfile.read(int(self.headers["Content-Length"]))
        body=json.loads(raw)
        if "Planeje UMA ação de terminal" in body["messages"][-1]["content"]:
            plan=json.dumps({"argv":["jls","--version"],"reason":"Conferir a versão do JLScript."})
            response=json.dumps({"message":{"content":plan},"usage":{}}).encode()
            self.send_response(200);self.send_header("Content-Type","application/json")
            self.send_header("Content-Length",str(len(response)));self.end_headers();self.wfile.write(response)
        else:
            self.rfile=io.BytesIO(raw)
            super().do_POST()


@unittest.skipUnless(os.name=="nt","Windows ConPTY")
class CloudConsole(unittest.TestCase):
    def setUp(self):
        self.fixture=packages.Packages(methodName="runTest");self.fixture.setUp()
        self.server=ThreadingHTTPServer(("127.0.0.1",0),AgentHandler)
        self.thread=threading.Thread(target=self.server.serve_forever,daemon=True);self.thread.start()
        package_root=Path(packages.JLS).parent.parent/"tools" if os.environ.get("JLS_TEST_INSTALLED")=="1" else ROOT
        self.fixture.env=mock_cloud_environment(self.fixture.work,self.fixture.env,"http://127.0.0.1:"+str(self.server.server_port),package_root)
        self.fixture.env["PYTHONIOENCODING"]="utf-8"
        if os.environ.get("JLS_TEST_INSTALLED")=="1":self.fixture.env.pop("JLS_AI_PATH",None)
        else:self.fixture.env["JLS_AI_PATH"]=str(ROOT/"JLS_AI/main.py")
        self.runtime_version=subprocess.check_output([str(packages.JLS), "--version"], encoding="utf-8", env=self.fixture.env, timeout=10).strip().splitlines()[0]
        self.settings=SettingsManager(Path(self.fixture.env["JLS_CONFIG_PATH"]),workspace_root=self.fixture.project)
        ProviderConfig(self.settings).update(model="valid")
        (self.fixture.project/"soma.jls").write_text("func soma(a,b) { return a+b }\nmostrar(soma(10,5))",encoding="utf-8")
    def tearDown(self):self.server.shutdown();self.server.server_close();self.thread.join();self.fixture.tearDown()
    def test_all_native_conversation_entry_points_use_remote_transport(self):
        payload=base64.b64encode(json.dumps({"type":"ask","message":"oi","cloud_approved":True}).encode()).decode()
        raw=base64.b64encode("oi".encode()).decode()
        for tail in [["ask","oi","--cloud-approved"],["ask-b64",raw,"--cloud-approved"],["protocol",payload]]:
            result=subprocess.run([str(packages.JLS),"--no-color","ai",*tail],env=self.fixture.env,cwd=self.fixture.project,capture_output=True,encoding="utf-8",timeout=20)
            self.assertEqual(result.returncode,0,result.stdout+result.stderr);self.assertIn("Olá",result.stdout)
            if tail[0]=="protocol":self.assertEqual(json.loads(result.stdout)["provider"],"ollama-cloud")
    def test_missing_key_has_no_bot_fallback(self):
        self.fixture.env["OLLAMA_API_KEY"]=""
        result=subprocess.run([str(packages.JLS),"ai"],env=self.fixture.env,cwd=self.fixture.project,input="",capture_output=True,encoding="utf-8",timeout=15)
        self.assertNotEqual(result.returncode,0);self.assertIn("jls ai login",result.stderr);self.assertNotIn("Você >",result.stdout)
    def test_shell_chat_model_stream_and_authorized_execution(self):
        with PtyProcess([str(packages.JLS),"--no-color"],self.fixture) as child:
            child.expect("jls>");offset=child.send("jls ai\r");child.expect("Autorizar mensagens",offset=offset)
            offset=child.send("s\r");child.expect("Você >",offset=offset)
            offset=child.send("Olá, quem é você?\r")
            child.expect("Olá,",offset=offset);child.expect("Você >",offset=offset)
            offset=child.send("Execute soma.jls\r");child.expect("Autorizar leitura e execução restrita",offset=offset);offset=child.send("s\r")
            child.expect("Código de saída: 0",offset=offset);self.assertIn("15",child.output()[offset:])
            child.expect("Enviar esta saída real",offset=offset);offset=child.send("s\r");child.expect("Olá,",offset=offset)
            child.expect("Você >",offset=offset);offset=child.send("sair\r");child.expect("jls>",offset=offset);offset=child.send("mostrar(42)\r");child.expect("42",offset=offset);child.send("sair\r");self.assertEqual(child.finish(),0)
    def test_cancel_stream_keeps_native_parent_alive(self):
        ProviderConfig(self.settings).update(model="cancel")
        with PtyProcess([str(packages.JLS),"ai"],self.fixture) as child:
            child.expect("Autorizar mensagens");offset=child.send("s\r");child.expect("Você >",offset=offset)
            offset=child.send("Crie uma função\r")
            child.expect("Olá,",offset=offset);offset=child.send("\x03");child.expect("Geração interrompida",offset=offset);child.expect("Você >",offset=offset);child.send("sair\r");self.assertEqual(child.finish(),0)
    def test_hidden_login_never_echoes_key(self):
        with PtyProcess([str(packages.JLS),"ai","login"],self.fixture) as child:
            child.expect("entrada oculta");child.send("fake-key-login-only\r");child.expect("Credencial protegida");self.assertEqual(child.finish(),0);self.assertNotIn("fake-key-login-only",child.output())

    def test_jlsai_alias_uses_one_consent_live_stream_and_cache_commands(self):
        with PtyProcess([str(packages.JLS),"--no-color"],self.fixture) as child:
            child.expect("jls>");offset=child.send("jlsai\r")
            child.expect("Autorizar mensagens",offset=offset);offset=child.send("s\r");child.expect("Você >",offset=offset)
            offset=child.send("oi\r");child.expect("Olá,",offset=offset);child.expect("Você >",offset=offset)
            offset=child.send("tudo bem?\r");child.expect("Olá,",offset=offset);child.expect("Você >",offset=offset)
            # ConPTY may repaint startup rows; verify the new turn itself never asks again.
            self.assertNotIn("Autorizar mensagens",child.output()[offset:])
            offset=child.send("/cache clear\r");child.expect("Cache limpo",offset=offset);child.expect("Você >",offset=offset)
            offset=child.send("/memory\r");child.expect("Conversas:",offset=offset);child.expect("Você >",offset=offset)
            output=child.output()
            self.assertNotIn("Pensando",output);self.assertNotIn("Consultando JLS_AI",output)
            offset=child.send("sair\r");child.expect("jls>",offset=offset);offset=child.send("mostrar(42)\r");child.expect("42",offset=offset)
            child.send("sair\r");self.assertEqual(child.finish(),0)

    def test_agent_proposes_cancels_and_executes_real_command_only_after_confirmation(self):
        with PtyProcess([str(packages.JLS),"--no-color"],self.fixture) as child:
            child.expect("jls>");offset=child.send("jlsai\r")
            child.expect("Autorizar mensagens",offset=offset);offset=child.send("s\r");child.expect("Você >",offset=offset)
            offset=child.send("/agent\r");child.expect("Agente ativo",offset=offset)
            offset=child.send("Confira a versão do JLScript\r")
            child.expect("Comando proposto",offset=offset);child.expect("Executar exatamente este comando?",offset=offset)
            self.assertNotIn("Código de saída: 0",child.output()[offset:])
            offset=child.send("n\r");child.expect("Nenhum comando executado",offset=offset);child.expect("Você >",offset=offset)
            offset=child.send("/exec jls --version\r");child.expect("Executar exatamente este comando?",offset=offset)
            offset=child.send("s\r");child.expect(self.runtime_version,offset=offset);child.expect("Código de saída: 0",offset=offset)
            child.expect("Pedir à IA uma análise",offset=offset);offset=child.send("n\r");child.expect("Você >",offset=offset)
            offset=child.send("/config colors off\r");child.expect("Configuração salva",offset=offset);child.expect("Você >",offset=offset)
            offset=child.send("/memory clear\r");child.expect("Limpar o contexto",offset=offset)
            offset=child.send("s\r");child.expect("Memória limpa",offset=offset);child.expect("Você >",offset=offset)
            offset=child.send("sair\r")
            child.expect("jls>",offset=offset)
            child.send("sair\r")
            self.assertEqual(child.finish(),0)


if __name__=="__main__":unittest.main()
