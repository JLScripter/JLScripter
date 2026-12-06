"""Authenticated local named pipe + actual ConPTY + persistent JLScript runtime."""
import ctypes
from ctypes import wintypes as wt
import json
import os
from pathlib import Path
import secrets
import sys
import threading
import time
import unittest
import uuid

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packages"))
import test_packages as packages
from test_confirmation_windows import PtyProcess

if os.name == "nt":
    from test_confirmation_windows import kernel
    kernel.CreateNamedPipeW.argtypes=[wt.LPCWSTR,wt.DWORD,wt.DWORD,wt.DWORD,wt.DWORD,wt.DWORD,wt.DWORD,wt.LPVOID]
    kernel.CreateNamedPipeW.restype=wt.HANDLE
    kernel.ConnectNamedPipe.argtypes=[wt.HANDLE,wt.LPVOID]
    kernel.DisconnectNamedPipe.argtypes=[wt.HANDLE]


class Peer:
    def __init__(self, fixture, trusted=True, wrong_token=False):
        self.fixture=fixture
        self.token=secrets.token_hex(32)
        self.name=r"\\.\pipe\jlshell-"+uuid.uuid4().hex
        self.handle=kernel.CreateNamedPipeW(self.name,3|0x80000,8,1,65536,65536,1000,None)
        if self.handle==ctypes.c_void_p(-1).value:raise ctypes.WinError(ctypes.get_last_error())
        fixture.env.update(JLS_BRIDGE_PIPE=self.name,JLS_BRIDGE_TOKEN=self.token,JLS_BRIDGE_OWNER_PID=str(os.getpid()))
        self.messages=[]
        self.condition=threading.Condition()
        self.trusted=trusted
        self.wrong_token=wrong_token
        self.closed=False
        self.thread=threading.Thread(target=self.read,daemon=True)
        self.thread.start()

    def send(self, value):
        data=(json.dumps(value,ensure_ascii=False)+"\n").encode("utf8")
        count=wt.DWORD()
        if not kernel.WriteFile(self.handle,data,len(data),ctypes.byref(count),None):raise ctypes.WinError(ctypes.get_last_error())

    def read(self):
        kernel.ConnectNamedPipe(self.handle,None)
        pending=b""
        buffer=ctypes.create_string_buffer(4096)
        count=wt.DWORD()
        while not self.closed:
            available=wt.DWORD()
            kernel.PeekNamedPipe.argtypes=[wt.HANDLE,wt.LPVOID,wt.DWORD,wt.LPVOID,ctypes.POINTER(wt.DWORD),wt.LPVOID]
            if not kernel.PeekNamedPipe(self.handle,None,0,None,ctypes.byref(available),None):break
            if not available.value:
                time.sleep(.01)
                continue
            if not kernel.ReadFile(self.handle,buffer,min(len(buffer),available.value),ctypes.byref(count),None) or not count.value:break
            pending+=buffer.raw[:count.value]
            while b"\n" in pending:
                line,pending=pending.split(b"\n",1)
                message=json.loads(line)
                if message.get("type")=="hello":
                    if message.get("token")!=self.token:return
                    self.send({"protocolVersion":1,"type":"hello","client":"vscode","clientVersion":"test",
                               "workspace":str(self.fixture.project),"trusted":self.trusted,
                               "token":"0"*64 if self.wrong_token else self.token})
                with self.condition:
                    self.messages.append(message)
                    self.condition.notify_all()

    def wait(self,predicate,timeout=8,after=0):
        deadline=time.monotonic()+timeout
        with self.condition:
            while time.monotonic()<deadline:
                for message in self.messages[after:]:
                    if predicate(message):return message
                self.condition.wait(max(.01,deadline-time.monotonic()))
        raise AssertionError("Local bridge did not respond to the expected protocol message")

    def request(self,operation,**fields):
        ident=uuid.uuid4().hex
        self.send({"protocolVersion":1,"type":"request","id":ident,"op":operation,**fields})
        return ident

    def response(self,ident):return self.wait(lambda message:message.get("type")=="response" and message.get("id")==ident)

    def close(self):
        self.closed=True
        kernel.DisconnectNamedPipe(self.handle)
        kernel.CloseHandle(self.handle)
        self.thread.join(timeout=2)


@unittest.skipUnless(os.name=="nt","Windows local named pipes required")
class LocalBridge(unittest.TestCase):
    def setUp(self):
        self.fixture=packages.Packages(methodName="runTest")
        self.fixture.setUp()
        self.fixture.env["TERM_PROGRAM"]="vscode"

    def launch(self, **options):
        self.peer=Peer(self.fixture,**options)
        return PtyProcess([str(packages.JLS),"--no-color","repl"],self.fixture)

    def tearDown(self):
        if hasattr(self,"peer"):self.peer.close()

    def connected(self):
        self.peer.wait(lambda message:message.get("event")=="connected")
        self.peer.wait(lambda message:message.get("event")=="ready" and message.get("ready") is True)

    def test_run_same_session_unicode_spaces_and_no_shell_injection(self):
        program=self.fixture.project/"ação com espaço $(literal).jls"
        result=self.fixture.project/"bridge-result.txt"
        program.write_text('import #file\nfile.escrever("bridge-result.txt", "REAL_BRIDGE")\nva fromBridge=42\n',encoding="utf8")
        with self.launch() as p:
            self.connected()
            response=self.peer.response(self.peer.request("runFile",path=str(program),explicitAction=True))
            self.assertTrue(response["ok"],response)
            self.assertEqual(result.read_text(encoding="utf8"),"REAL_BRIDGE")
            p.send('file.escrever("same-session.txt", fromBridge)\r')
            deadline=time.monotonic()+8
            while time.monotonic()<deadline and not (self.fixture.project/"same-session.txt").exists():time.sleep(.02)
            self.assertEqual((self.fixture.project/"same-session.txt").read_text(),"42")
            p.send('.exit\r');self.assertEqual(p.finish(),0)

    def test_typed_clear_aliases_and_shortcut_request_frontend_clear(self):
        with self.launch() as p:
            self.connected()
            for command in ('clear\r','limpar\r','cls\r','\x0c'):
                offset=len(self.peer.messages)
                p.send(command)
                self.peer.wait(lambda message:message.get('type')=='event' and
                    message.get('event')=='clearScreen',after=offset)
            p.send('sair\r')
            self.assertEqual(p.finish(),0)

    def test_rejects_outside_workspace_and_missing_explicit_action(self):
        outside=self.fixture.work/"outside.jls"
        outside.write_text('mostrar("MUST_NOT_EXECUTE")',encoding="utf8")
        inside=self.fixture.project/"inside.jls"
        inside.write_text('mostrar("MUST_NOT_EXECUTE")',encoding="utf8")
        with self.launch() as p:
            self.connected()
            for path,explicit in ((outside,True),(inside,False)):
                response=self.peer.response(self.peer.request("runFile",path=str(path),explicitAction=explicit))
                self.assertFalse(response["ok"],response)
            p.send('.exit\r');self.assertEqual(p.finish(),0)
            self.assertNotIn("MUST_NOT_EXECUTE",p.output())

    def test_rejects_busy_editor_and_malformed_protocol_without_killing_shell(self):
        program=self.fixture.project/"inside.jls"
        program.write_text('mostrar("MUST_NOT_EXECUTE")',encoding="utf8")
        with self.launch() as p:
            self.connected()
            offset=p.send('va typing')
            p.expect('typing',offset)
            response=self.peer.response(self.peer.request("runFile",path=str(program),explicitAction=True))
            self.assertFalse(response["ok"],response)
            self.peer.send({"protocolVersion":999,"type":"request","id":"bad","op":"shell","command":"evil"})
            p.send('\x03.exit\r');self.assertEqual(p.finish(),0)

    def test_untrusted_handshake_keeps_user_shell_operational(self):
        with self.launch(trusted=False) as p:
            self.peer.wait(lambda message:message.get("type")=="hello")
            p.send('mostrar("LOCAL_ONLY")\r.exit\r')
            self.assertEqual(p.finish(),0)
            self.assertNotIn('"event": "connected"',str(self.peer.messages))
            self.assertIn("LOCAL_ONLY",p.output())

    def test_wrong_secret_never_authenticates(self):
        with self.launch(wrong_token=True) as p:
            self.peer.wait(lambda message:message.get("type")=="hello")
            p.send('.exit\r');self.assertEqual(p.finish(),0)
            self.assertFalse(any(message.get("event")=="connected" for message in self.peer.messages))

    def test_stop_console_input_and_native_ui_then_type_again(self):
        program=self.fixture.project/"cancel.jls"
        ready=self.fixture.project/"cancel-ready.txt"
        with self.launch() as p:
            self.connected()
            for index,(source,pending,password) in enumerate((
                ('va answer=ler("Cancelar: ")','resposta descartada',False),
                ('va secret=senha("Cancelar senha: ")','never-show-secret',True),
                ('import #ui\nva app=ui.window()\napp.title("JLShell cancel test")\napp.ui({ p("Real UI") })\napp.open()','',False))):
                ready.unlink(missing_ok=True)
                program.write_text(('import #file\n' if index==0 else '')+'file.escrever("cancel-ready.txt","READY")\n'+source,encoding="utf8")
                run=self.peer.request("runFile",path=str(program),explicitAction=True)
                deadline=time.monotonic()+8
                while time.monotonic()<deadline and not ready.exists():time.sleep(.02)
                self.assertTrue(ready.exists(),p.output())
                if pending:p.send(pending)
                time.sleep(.2)
                prompt_offset=len(p.output())
                self.peer.response(self.peer.request("stop",explicitAction=True))
                self.assertEqual(self.peer.response(run).get("exitCode"),130,p.output())
                p.expect("jls>",prompt_offset)
                result=self.fixture.project/f"after-stop-{index}.txt"
                manual_cursor=len(self.peer.messages)
                p.send(f'file.escrever("{result.name}",42)\r')
                deadline=time.monotonic()+8
                while time.monotonic()<deadline and not result.exists():time.sleep(.02)
                self.assertTrue(result.exists(),f"process wait={kernel.WaitForSingleObject(p.process.process,0)}\n"+p.output())
                self.assertEqual(result.read_text(),"42",p.output())
                if password:self.assertNotIn(pending,p.output())
                # A file written by the program is not a readiness handshake.
                # Wait for this manual execution's end and its subsequent ready
                # event before submitting another structured runFile request.
                ended=self.peer.wait(lambda message:message.get("event")=="state" and message.get("executing") is False,after=manual_cursor)
                end_cursor=next(i for i,message in enumerate(self.peer.messages) if message is ended)
                self.peer.wait(lambda message:message.get("event")=="ready" and message.get("ready") is True,after=end_cursor+1)
            p.send('.exit\r');self.assertEqual(p.finish(),0)
            transcript=self.fixture.work/"cancel-session.txt"
            transcript.write_text(p.output(),encoding="utf8")
            print(f"Real cancellation transcript: {transcript}",flush=True)


if __name__=="__main__":unittest.main()
