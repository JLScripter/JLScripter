"""Test-only process interception: Cloud host routed to a controlled loopback server.

Nothing in the distributed package reads these variables or loads this hook.
"""
from pathlib import Path
import os


def mock_cloud_environment(directory,base_env,url,package_root):
    hook=Path(directory)/"cloud-test-hook";hook.mkdir(parents=True,exist_ok=True)
    source="""import sys,os
sys.path.insert(0,os.environ['JLS_FIXTURE_PACKAGE_ROOT'])
from JLS_AI.providers.http_chat import HTTPChatProvider
_original=HTTPChatProvider.__init__
def _controlled(self,base_url,key='',**options):
    if base_url=='https://ollama.com':base_url=os.environ['JLS_FIXTURE_UPSTREAM']
    _original(self,base_url,key,**options)
HTTPChatProvider.__init__=_controlled
"""
    (hook/"sitecustomize.py").write_text(source,encoding="utf-8")
    clean = {k: v for k, v in base_env.items()
             if not k.upper().startswith(("JLS_AI_", "OLLAMA_"))}
    env_file = Path(directory).resolve() / "cloud-test.env"
    env_file.write_text("JLS_AI_PROVIDER_ORDER=primary\n", encoding="utf-8")
    return {**clean,"JLS_AI_ENV_FILE":str(env_file),"PYTHONPATH":str(hook),"JLS_FIXTURE_UPSTREAM":url,
            "JLS_FIXTURE_PACKAGE_ROOT":str(package_root),"OLLAMA_API_KEY":"test-key-not-personal","PYTHONDONTWRITEBYTECODE":"1"}
