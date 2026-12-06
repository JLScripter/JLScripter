"""Model command proposals are data; only a separate user confirmation can execute them."""
import json
import os
import re
import shutil
import subprocess
import unicodedata
from pathlib import Path

from ..core.permissions import PermissionManager
from ..core.provider_environment import read_environment
from ..integration.runtime_input import run_runtime
from .resource_limits import ProcessLimits


class CommandAgent:
    def __init__(self,assistant):
        self.ai=assistant
        self.root=assistant.settings.workspace_root.resolve()
        self.permissions=PermissionManager(assistant.settings)

    @staticmethod
    def validate(argv):
        if not isinstance(argv,list) or not 1<=len(argv)<=64:
            raise ValueError("O comando deve ser uma lista de 1 a 64 argumentos.")
        if any(not isinstance(a,str) or not a or len(a)>8000 or
               any(ord(c)<32 or ord(c)==127 or unicodedata.category(c)=="Cf" for c in a) for a in argv):
            raise ValueError("Argumentos de comando inválidos.")
        return argv

    def propose(self,request,*,approved=False,session=None):
        prompt=("Planeje UMA ação de terminal para este projeto JLScript. Não execute nada. "
                'Responda somente JSON {"argv":["programa","argumento"],"reason":"motivo curto"}. '
                "Use argumentos separados, não combine comandos com operadores de shell. "
                "Use jls para validar, compilar, testar ou executar JLScript. "
                "Não leia credenciais, .env ou arquivos internos. Se não houver comando seguro ou o pedido for apenas uma pergunta, "
                'retorne {"argv":[],"reason":"explique o que falta"}. '
                "O diretório de execução é o workspace atual. Pedido do usuário:\n"+request)
        response=self.ai.process(prompt,approved=approved,session=session,role="agent")
        block=re.fullmatch(r"\s*```(?:json)?\s*\n(.*?)```\s*",response.text,re.S)
        try:doc=json.loads(block[1] if block else response.text)
        except ValueError:raise ValueError("O modelo não retornou um plano válido; nenhum comando foi executado.") from None
        if not isinstance(doc,dict) or set(doc)-{"argv","reason"} or not isinstance(doc.get("reason"),str) or len(doc["reason"])>1200:
            raise ValueError("Plano inválido; nenhum comando foi executado.")
        if doc.get("argv")==[]:return doc
        doc["argv"]=self.validate(doc.get("argv"))
        return doc

    def execute(self,argv,approve=None,timeout=30):
        argv=list(self.validate(argv))
        self.permissions.require("execute",approve)
        # Always require approval of the exact argv, even for an 'allow' workspace.
        if approve is None or approve("command:"+json.dumps(argv,ensure_ascii=False)) is not True:
            raise PermissionError("Comando não confirmado; nada foi executado.")
        executable=argv[0]
        if executable.lower() in {"jls","jls.exe"} and os.environ.get("JLS_EXECUTABLE"):
            executable=os.environ["JLS_EXECUTABLE"]
        executable=shutil.which(executable) if not Path(executable).is_absolute() else executable
        if not executable or not Path(executable).is_file():
            raise FileNotFoundError("Programa não encontrado no PATH.")
        # .cmd/.bat have implicit shell interpretation on Windows; use an explicit interpreter
        # in the reviewed argv if the user really needs such a script.
        if Path(executable).suffix.lower() in {".cmd",".bat"}:
            raise ValueError("Scripts .cmd/.bat exigem um interpretador explícito no comando confirmado.")
        env={k:v for k,v in os.environ.items() if not any(s in k.upper() for s in ("KEY","TOKEN","SECRET","PASSWORD"))
             and k not in {"JLS_AI_ENV_FILE","JLS_AI_ENV_DIRECTORY","PYTHONPATH"}}
        guard=lambda process:ProcessLimits(process,memory=1024*1024*1024,process_count=16)
        try:
            result=run_runtime([str(executable),*argv[1:]],cwd=str(self.root),timeout=min(120,max(1,timeout)),
                               max_output=128000,process_guard=guard,environment=env)
        except subprocess.TimeoutExpired:raise TimeoutError("Comando interrompido por tempo limite; nenhum sucesso foi declarado.") from None
        # Redact configured credentials even if a user-approved program prints them.
        values=read_environment(self.ai.settings)
        secrets=[v for k,v in values.items() if v and k.endswith("API_KEY")]
        for secret in secrets:
            result.stdout=result.stdout.replace(secret,"[credencial ocultada]")
            result.stderr=result.stderr.replace(secret,"[credencial ocultada]")
        return result
