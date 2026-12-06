"""User-selected native programs, live I/O, UI and persistent assisted terminal."""
import ctypes
import os
from pathlib import Path
import subprocess
import tempfile
import time
import unittest
import uuid
from unittest.mock import patch
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get('JLS_EXECUTABLE', ROOT/'build/jls.exe'))


class TerminalSession(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='jls-terminal-session-')
        self.addCleanup(self.temp.cleanup)
        self.work = Path(self.temp.name)
        self.env = {k:v for k,v in os.environ.items() if not any(s in k.upper() for s in ('KEY','TOKEN','PASSWORD','SECRET'))}
        self.env.update(JLS_EXECUTABLE=str(EXE), JLS_AI_PATH=str(ROOT/'JLS_AI/main.py'),
                        JLS_NO_UPDATE_CHECK='1', PYTHONIOENCODING='utf-8',
                        JLS_CONFIG_PATH=str(self.work/'settings'), JLS_AI_ENV_FILE=str(self.work/'.env'))
        if os.environ.get('JLS_TEST_INSTALLED') == '1':
            self.env.pop('JLS_AI_PATH', None)
        (self.work/'.env').write_text('# No external providers configured in this test.\n', encoding='utf8')

    def script(self, name, code):
        path = self.work/name
        path.write_text(code, encoding='utf8')
        return path

    def execute(self, path, input='sair\n', timeout=25):
        result = subprocess.run([str(EXE), 'ai', 'terminal', str(path)], input=input.encode('utf8'),
                                cwd=self.work, env=self.env, capture_output=True, timeout=timeout)
        raw = (result.stdout+result.stderr).decode('utf8')
        self.assertNotIn('\r\r\n', raw, 'native CRLF must not be translated twice')
        output = raw.replace('\r\n','\n')
        self.assertEqual(result.returncode, 0, output)
        return output

    def test_native_files_and_unicode_stdin_without_cloud(self):
        path = self.script('ação real.jls', 'va nome=chat("Nome: ")\nfile.write("result.txt",nome)\nmostrar("RESULT="+nome)')
        output = self.execute(path, 'João 🧪\nsair\n')
        self.assertIn('RESULT=João 🧪', output)
        self.assertEqual((self.work/'result.txt').read_text(encoding='utf8'), 'João 🧪')
        self.assertIn('Execução concluída.', output)

    def test_reuse_terminal_with_another_quoted_file(self):
        first = self.script('first.jls', 'mostrar("FIRST")')
        second = self.script('second ação.jls', 'mostrar("SECOND")')
        output = self.execute(first, '.run "'+str(second)+'"\nsair\n')
        self.assertIn('FIRST', output); self.assertIn('SECOND', output)
        self.assertEqual(output.count('Execução concluída.'), 2)

    def test_actual_error_and_rerun_do_not_close_session(self):
        first = self.script('bad.jls', 'mostrar(1/0)')
        second = self.script('good.jls', 'mostrar("RECOVERED")')
        output = self.execute(first, '.run "'+str(second)+'"\nsair\n')
        self.assertIn('Execução finalizada com erro', output)
        self.assertIn('RECOVERED', output)
        self.assertEqual(output.count('Execução concluída.'), 1)

    def test_user_program_has_no_agent_ten_second_deadline(self):
        path = self.script('long.jls','esperar(11 seconds)\nmostrar("LONG_COMPLETED")')
        self.assertIn('LONG_COMPLETED', self.execute(path))

    def test_stream_output_larger_than_retained_context(self):
        path = self.script('output.jls', 'mostrar("x".repeat(70000))\nmostrar("OUTPUT_END")')
        output = self.execute(path)
        self.assertGreater(len(output),70000)
        self.assertIn('OUTPUT_END',output)
        self.assertNotIn('Limite de saída',output)

    def test_no_provider_consent_means_no_model_request(self):
        path = self.script('hello.jls', 'mostrar("LOCAL_ONLY")')
        output = self.execute(path, 'explique este código\nsair\n')
        self.assertIn('Nada enviado', output)

    def test_model_receives_real_code_and_failed_result_only_after_consent(self):
        import sys
        sys.path.insert(0,str(ROOT))
        from JLS_AI.integration.terminal_session import run_terminal_session
        path = self.script('diagnostic.jls', 'mostrar("ACTUAL_OUTPUT")\nmostrar(1/0)')
        requests = []
        class FakeAssistant:
            def process(self, message, **options):
                requests.append((message, options)); return SimpleNamespace(text='Teste de contexto')
            def close(self): pass
        with patch.dict(os.environ,self.env), patch('builtins.input',side_effect=['Explique o erro','sair']), \
             patch('JLS_AI.integration.provider_cli.confirm',return_value=True), \
             patch('JLS_AI.integration.provider_cli.render',side_effect=lambda text,ai:text), \
             patch('JLS_AI.core.assistant.Assistant',FakeAssistant):
            self.assertEqual(run_terminal_session(path),1)
        self.assertEqual(len(requests),1)
        message,options=requests[0]
        self.assertIn('ACTUAL_OUTPUT',message)
        self.assertIn('"exit_code": 1',message)
        self.assertIn('1/0',message)
        self.assertTrue(options['approved'])

    @unittest.skipUnless(os.name=='nt','Native Windows UI')
    def test_native_ui_style_window_runs_until_closed(self):
        title = 'JLS-AI-UI-'+uuid.uuid4().hex
        path = self.script('uiStyle.jls', 'import [#ui,#style]\nva app=ui.window()\napp.title("'+title+'")\napp.ui({p("REAL_UI")})\napp.style({width:400px,height:300px})\napp.open()\nmostrar("UI_CLOSED")')
        user = ctypes.WinDLL('user32',use_last_error=True)
        user.FindWindowW.argtypes=[ctypes.c_wchar_p,ctypes.c_wchar_p]
        user.FindWindowW.restype=ctypes.c_void_p
        user.PostMessageW.argtypes=[ctypes.c_void_p,ctypes.c_uint,ctypes.c_size_t,ctypes.c_ssize_t]
        process = subprocess.Popen([str(EXE),'ai','terminal',str(path)],cwd=self.work,env=self.env,
                                   stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
        window = None
        try:
            deadline=time.monotonic()+15
            while time.monotonic()<deadline and process.poll() is None:
                window=user.FindWindowW(None,title)
                if window:break
                time.sleep(.05)
            self.assertTrue(window,'No real UI window opened')
            self.assertIsNone(process.poll(),'UI closed before the user closed it')
            user.PostMessageW(window,0x10,0,0)
            stdout,stderr=process.communicate('sair\n'.encode(),timeout=15)
            output=(stdout+stderr).decode('utf8')
            self.assertEqual(process.returncode,0,output)
            self.assertIn('UI_CLOSED',output)
        finally:
            if window:user.PostMessageW(window,0x10,0,0)
            if process.poll() is None:process.kill()
            process.wait(timeout=5)


if __name__=='__main__':unittest.main(verbosity=2)
