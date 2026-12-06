"""Real loopback HTTP: no mocks, external accounts, providers or internet."""
import json
import os
from pathlib import Path
import subprocess
import socket
import ssl
import tempfile
import threading
import time
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get('JLS_EXECUTABLE', ROOT / 'build/jls.exe'))


class Handler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *_):
        pass

    def serve(self):
        path = self.path.split('?')[0]
        if path.endswith('/slow'):
            time.sleep(1.2)
        body = self.rfile.read(int(self.headers.get('Content-Length', '0')))
        status, mime = 200, 'application/json'
        if path.endswith('/text'):
            payload, mime = 'Olá JLScript 👋'.encode(), 'text/plain; charset=utf-8'
        elif path.endswith('/binary'):
            payload, mime = bytes([0, 255, 128, 13, 10]), 'application/octet-stream'
        elif path.endswith('/empty'):
            payload, status = b'', 204
        elif path.endswith('/invalid'):
            payload = b'{broken'
        elif path.endswith('/surrogate'):
            payload = b'"\\uD800"'
        elif path.endswith('/primitive'):
            payload = b'true'
        elif path.endswith('/list'):
            payload = b'[1,{"name":"Lucas"},null]'
        elif path.endswith('/users-list'):
            payload = b'[{"nome":"Lucas"},{"nome":"Ana"}]'
        elif path.endswith('/escaped'):
            payload = b'"\\uD83D\\uDE00"'
        elif path.endswith('/badtext'):
            payload, mime = b'\xff', 'text/plain'
        elif path.endswith('/deep'):
            payload = b'[' * 150 + b'0' + b']' * 150
        elif path.endswith('/large'):
            payload, mime = b'x' * 8192, 'application/octet-stream'
        elif path.endswith('/cross') or path.endswith('/loop') or path.endswith('/redirect'):
            self.send_response(302)
            destination = 'http://localhost:' + str(self.server.server_port) + '/api/echo' if path.endswith('/cross') else '/loop' if path.endswith('/loop') else '/api/echo'
            self.send_header('Location', destination)
            self.send_header('Content-Length', '0')
            self.end_headers()
            return
        else:
            if path.endswith('/missing'):
                status = 404
            elif path.endswith('/server-error'):
                status = 500
            payload = json.dumps(dict(method=self.command, path=self.path,
                body=body.decode('utf-8', errors='replace'), bodyHex=body.hex(), headers={k.lower():v for k,v in self.headers.items()},
                data=[{'name': 'Lucas'}, 2], unicode='ação 😀'), ensure_ascii=False).encode()
        self.send_response(status)
        self.send_header('Content-Type', mime)
        self.send_header('X-Real-Server', 'loopback')
        self.send_header('Content-Length', str(len(payload)))
        self.end_headers()
        try:
            if self.command != 'HEAD':
                self.wfile.write(payload)
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            pass

    do_GET = do_POST = do_PUT = do_PATCH = do_DELETE = do_HEAD = serve

    def handle(self):
        try:
            super().handle()
        except (ConnectionResetError, ConnectionAbortedError):
            pass  # Expected when the real client aborts or rejects an oversized body.


class NativeApiTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server = ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        cls.worker = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.worker.start()
        cls.base = f'http://127.0.0.1:{cls.server.server_port}'

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()
        cls.worker.join()

    def run_code(self, code, success=True, marker='PASS'):
        code = code.replace('BASE', self.base)
        with tempfile.TemporaryDirectory(prefix='jls-native-api-') as temp:
            path = Path(temp) / 'real.jls'
            path.write_text(code, encoding='utf-8')
            env = dict(os.environ, JLS_NO_UPDATE_CHECK='1')
            result = subprocess.run([str(EXE), 'run', str(path)], cwd=ROOT,
                capture_output=True, text=True, encoding='utf-8', errors='replace', env=env, timeout=20)
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode == 0, success, f'exit={result.returncode}\n{output}')
        self.assertIn(marker, output)
        return output

    def flow(self, body):
        return self.run_code('fluxo func main() {\n' + body + '\nmostrar("PASS")\n}\nmain()')

    def test_get_real_and_response_fields(self):
        self.flow('''va req = api("BASE/api").get("/echo")
if (!req.loading) { lanca erro("initial loading") }
va res = aguarda req
if (!req.done || req.failed || req.cancelled) { lanca erro("states") }
if (res.status != 200 || !res.ok || res.method != "GET") { lanca erro("response") }
if (res.dados.path != "/api/echo") { lanca erro("base join") }
if (res.headers["X-Real-Server"] != "loopback") { lanca erro("headers case") }
if (res.json().unicode != "ação 😀") { lanca erro("unicode") }
if (res.data.data.tamanho() != 2) { lanca erro("native list") }
if (res.size <= 0 || res.time < 0) { lanca erro("metrics") }
if (req.cancel()) { lanca erro("cancel completed") }''')

    def test_all_verbs_and_json_bodies(self):
        self.flow('''va client = api("BASE/api/echo")
va p = aguarda client.post({name: "Lucas"})
if (p.data.method != "POST") { lanca erro("post") }
va u = aguarda client.put({n: 2})
if (u.data.method != "PUT") { lanca erro("put") }
va t = aguarda client.patch([1, 2])
if (t.data.method != "PATCH") { lanca erro("patch") }
va d = aguarda client.delete()
if (d.data.method != "DELETE") { lanca erro("delete") }
if (p.data.headers["content-type"] != "application/json") { lanca erro("content type") }''')

    def test_namespace_helpers_req_and_import_identity(self):
        self.flow('''import #api
import #api
import #api como same
va r = aguarda api.get("BASE/api/echo")
va p = aguarda same.post("BASE/api/echo", {n: 3})
va q = aguarda api.req({url: "BASE/api/echo", method: "PATCH", body: "raw"})
if (r.status != 200 || p.status != 200 || q.data.body != "raw") { lanca erro("namespace") }''')

    def test_import_does_not_overwrite_user_shadow(self):
        self.run_code('va api = 123\nimport #api',False,'em uso')

    def test_cfg_snapshot_headers_query(self):
        self.flow('''va client = api("BASE/api")
client.cfg({headers: {"X-Custom": "first"}, query: {q: "ação &?", page: 2}})
va first = client.get("/echo")
client.cfg({headers: {"x-custom": "second"}})
va second = client.get("/echo")
va a = aguarda first
va b = aguarda second
if (a.data.headers["x-custom"] != "first" || b.data.headers["x-custom"] != "second") { lanca erro("snapshot") }
if (a.data.path != "/api/echo?page=2&q=a%C3%A7%C3%A3o%20%26%3F") { lanca erro("query percent encoding") }''')

    def test_decoding_text_bytes_empty_http_error(self):
        self.flow('''va a = aguarda api.get("BASE/text")
if (a.data != "Olá JLScript 👋" || a.txt() != a.data) { lanca erro("text") }
va b = aguarda api.get("BASE/binary")
if (b.bytes().tamanho != 5) { lanca erro("binary") }
va c = aguarda api.get("BASE/empty")
if (c.data != null || c.status != 204) { lanca erro("empty") }
va d = aguarda api.get("BASE/missing")
if (d.ok || d.status != 404) { lanca erro("http404 is response") }
va serverError = aguarda api.get("BASE/server-error")
if(serverError.ok || serverError.status!=500 || serverError.data.method!="GET"){throw error("HTTP500 must preserve response/body")}
va e = aguarda api.get("BASE/primitive")
if (e.data != true) { lanca erro("primitive") }''')

    def test_bytes_body_and_head(self):
        self.flow('''import #crypto
va binary = crypto.base64.decodeBytes("AP+ADQo=")
va r = aguarda api.req({url:"BASE/echo",method:"POST",body:binary,headers:{"Content-Type":"application/octet-stream"}})
if(r.data.bodyHex!="00ff800d0a"){throw error("binary upload")}
va h = aguarda api.req({url:"BASE/echo",method:"HEAD"})
if(h.status!=200 || h.data!=null || h.size!=0){throw error("HEAD")}
va b = aguarda api.get("BASE/binary")
tenta {b.txt();throw error("invalid binary text accepted")} pegar(e){if(e.type!="ApiBodyError"){throw error("binary text error")}}''')

    def test_failed_request_state_and_cached_json(self):
        self.flow('''va bad = api.get("BASE/invalid")
tenta {va value = aguarda bad;throw error("invalid JSON accepted")} pegar(e){
if(!bad.failed || bad.done || bad.loading || bad.cancelled || bad.status!=200){throw error("failed state")}
if(bad.error!=e || bad.erro!=e){throw error("error alias identity")}}
va good = aguarda api.get("BASE/echo")
va parsed = good.json()
parsed.unicode = "cached"
if(good.data.unicode!="cached" || good.json().unicode!="cached"){throw error("JSON cache") }''')

    def test_json_errors_surrogates(self):
        self.flow('''va count = 0
tenta { va a = aguarda api.get("BASE/invalid") } pegar(e) { if(e.type == "ApiJsonError") {count = count + 1} }
tenta { va b = aguarda api.get("BASE/surrogate") } pegar(e) { if(e.tipo == "ApiJsonError") {count = count + 1} }
if (count != 2) { lanca erro("JSON errors") }''')

    def test_owned_list_callbacks_and_escaped_unicode(self):
        self.flow('''va r = aguarda api.get("BASE/users-list")
va count = 0
r.dados.paraCada(func(user){mostrar(user.nome);count++})
if(count!=2){throw error("native List callbacks")}
va escaped = aguarda api.get("BASE/escaped")
if(escaped.data!="😀"){throw error("escaped surrogate pair") }''')

    def test_timeout_real(self):
        self.flow('''tenta { va a = aguarda api.get("BASE/slow", {timeout: 40})
lanca erro("missing timeout") } pegar(e) {
if (e.type != "ApiTimeoutError" || !e.timeout) { lanca erro("timeout category") }
}''')

    def test_cancel_real_and_idempotence(self):
        self.flow('''va r = api.get("BASE/slow")
if (!r.cancelar() || r.cancel()) { lanca erro("cancel idempotence") }
if (!r.cancelado || r.feito || r.falhou) { lanca erro("cancel states") }
tenta { va a = aguarda r } pegar(e) {
if (e.type != "ApiCancelError" || !e.cancelled) { lanca erro("cancel error") }
}''')

    def test_pipeline_pt_and_en(self):
        self.flow('''va p = api.get("BASE/echo").entao(func(res) {retorne res.data.method}).then(func(value) {retorne value + "!"}).fim(func(){mostrar("cleanup")})
if (aguarda p != "GET!") { lanca erro("pipeline forwarding") }
va q = api.get("BASE/invalid").catch(func(e){return e.type}).finally(func(){mostrar("final")})
if (aguarda q != "ApiJsonError") { lanca erro("pipeline catch") }''')

    def test_async_closure_assimilation(self):
        self.flow('''func factory(prefix) {
return fluxo func() {va r = aguarda api.get("BASE/echo"); return prefix + r.data.method}
}
va f = factory("retained:")
if (aguarda f() != "retained:GET") { lanca erro("closure") }
va result = api.get("BASE/echo").then(async func(r){va p = await api.get("BASE/primitive");return p.data})
if (aguarda result != true) {lanca erro("async assimilation") }''')

    def test_try_finally_and_throw_generic(self):
        self.flow('''va done = false
tenta {lanca erro("message")} pegar(e) {if(e.message != "message"){lanca erro("throw value")}} fim {done = true}
if(!done){lanca erro("finally")}
try {throw error("english")} catch(e) {if(e.message != "english"){throw error("throw english")}} finally {mostrar("cleanup-en")}
va fim = 7
func pegar(x) {return x}
if (pegar(fim) != 7) { lanca erro("contextual identifiers") }''')

    def test_await_type_and_sync_context(self):
        self.flow('''tenta {va n = aguarda 5;throw error("primitive await allowed")} pegar(e){if(e.type!="AsyncTypeError"){throw error("await type")}}
func ordinary(){return aguarda api.get("BASE/echo")}
tenta {ordinary();throw error("sync await allowed")} pegar(e){if(e.type!="AsyncContextError"){throw error("sync await")}}''')

    def test_pt_en_async_aliases(self):
        self.run_code('''fluxo func pt() {tenta {va r=aguarda api.get("BASE/echo");retorne r.status} pegar(e){lanca e} fim{mostrar("PT")}}
async func en() {try {let r=await api.get("BASE/echo");return r.status} catch(e){throw e} finally{show("EN")}}
async func main(){if(await pt()!=await en()){throw error("alias mismatch")}show("PASS")}
main()''')

    def test_async_finally_waits_for_cleanup(self):
        self.flow('''va value = api.get("BASE/echo").then(func(r){return 7}).finally(async func(){va r = await api.get("BASE/primitive");if(r.data!=true){throw error("async cleanup")}})
if(aguarda value!=7){throw error("cleanup must preserve value") }''')

    def test_await_outside_async_diagnostic(self):
        self.run_code('va r = aguarda api.get("BASE/echo")', False, 'AsyncContextError')

    def test_validation_and_no_secret_output(self):
        output = self.flow('''tenta {api("file:///secret")} pegar(e) {mostrar(e.type)}
tenta {api.get("BASE/echo",{headers:{"bad\\r\\nname":"value"}})} pegar(e) {mostrar(e.type)}
tenta {api.get("BASE/echo",{timeout: -1})} pegar(e) {mostrar(e.type)}
mostrar(api("BASE/echo?token=DO_NOT_PRINT"))''')
        self.assertNotIn('DO_NOT_PRINT', output)
        self.assertIn('ApiUrlError', output)
        self.assertIn('ApiHeaderError', output)

    def test_limit_and_redirect(self):
        self.flow('''tenta {va r = aguarda api.get("BASE/large",{maxResponseBytes: 128})} pegar(e) {
if(e.type != "ApiBodyError") {lanca erro("body cap")}}
va q = aguarda api.get("BASE/redirect")
if(q.status != 200 || q.data.path != "/api/echo") {lanca erro("redirect")}
va n = aguarda api.get("BASE/redirect",{redirects: false})
if(n.status != 302) {lanca erro("redirect off")}''')

    def test_many_concurrent_requests(self):
        self.flow('''va pending = []
para(va i = 0; i < 24; i++) {pending.adicionar(api.get("BASE/echo"))}
para(va i = 0; i < 24; i++) {va r = aguarda pending[i]; if(r.status != 200){lanca erro("pool")}}''')

    def test_async_call_does_not_block_following_statement(self):
        output=self.run_code('''fluxo func load(){va r = aguarda api.get("BASE/slow");mostrar("response")}
load()
mostrar("after-call")
mostrar("PASS")''')
        self.assertLess(output.index('after-call'),output.index('response'))

    def test_bounded_queue_and_cleanup(self):
        self.flow('''va requests = []
para(va i=0;i<180;i++){requests.adicionar(api.get("BASE/slow"))}
va full = 0
para(va i=0;i<180;i++){
va r=requests[i]
if(r.failed){if(r.error.type=="AsyncQueueError"){full++}}
r.catch(func(e){return null})
r.cancel()
}
if(full==0){throw error("queue was unbounded") }''')

    def test_error_shutdown_cancels_pending_network(self):
        started=time.monotonic()
        self.run_code('api.get("BASE/slow")\nthrow error("intentional-stop")',False,'intentional-stop')
        self.assertLess(time.monotonic()-started,3)

    def test_pipeline_error_and_finally_semantics(self):
        self.flow('''va result = api.get("BASE/echo").then(func(r){throw error("callback failure")}).then(func(v){throw error("must skip")}).catch(func(e){return e.message}).finally(func(){return 123})
if (aguarda result != "callback failure") {throw error("finally changed result")}
va cleanup = api.get("BASE/echo").finally(func(){throw error("cleanup failure")}).catch(func(e){return e.message})
if (aguarda cleanup != "cleanup failure") {throw error("finally rejection")}
va req = api.get("BASE/slow")
va handled = req.catch(func(e){return e.type}).finally(func(){mostrar("cancel-final")})
req.cancel()
if(aguarda handled != "ApiCancelError"){throw error("cancel catch") }''')

    def test_late_observer_and_repeated_await(self):
        self.flow('''va req = api.get("BASE/echo")
va a = aguarda req
va b = aguarda req
if(a != b){throw error("different response instance")}
va c = aguarda req.then(func(r){return r.status})
if(c != 200){throw error("late observer") }''')

    def test_timer_cancellation_in_flight(self):
        started = time.monotonic()
        self.flow('''va req = api.get("BASE/slow")
tempo.depois(50 ms,func(){req.cancel()})
tenta {va r = aguarda req;throw error("missing cancellation")} pegar(e){
if(e.type != "ApiCancelError"){throw error("live cancel")}}
va elapsed = req.time
esperar(20 ms)
if(req.time != elapsed){throw error("time must stop") }''')
        self.assertLess(time.monotonic()-started, 3)

    def test_timer_callback_starts_request(self):
        output=self.run_code('''tempo.depois(10 ms,func(){
api.get("BASE/echo").then(func(r){if(r.status != 200){throw error("timer HTTP")} mostrar("PASS")})
})''')
        self.assertEqual(output.count('PASS'),1)

    def test_list_json_depth_and_text_validation(self):
        self.flow('''va a = aguarda api.get("BASE/list")
if(a.data.tamanho()!=3 || a.data[1].name!="Lucas"){throw error("list")}
tenta {va b = aguarda api.get("BASE/deep");throw error("missing depth limit")} pegar(e){if(e.type!="ApiJsonError"){throw error("depth error")}}
tenta {va c = aguarda api.get("BASE/badtext");throw error("missing UTF8 error")} pegar(e){if(e.type!="ApiBodyError"){throw error("UTF8 error")}}''')

    def test_raw_string_and_reserved_envelope(self):
        self.flow('''va c = api("BASE/echo")
va a = aguarda c.post("raw text")
if(a.data.body!="raw text"){throw error("raw body")}
va global = aguarda api.post("BASE/echo","raw global",{headers:{"Content-Type":"text/plain"}})
if(global.data.body!="raw global" || global.data.path!="/echo"){throw error("global raw body/config")}
va b = aguarda c.post("",{body:"raw envelope",headers:{"Content-Type":"text/plain"}})
if(b.data.body!="raw envelope"){throw error("envelope")}
va d = aguarda c.post("",{body:"JSON property"},{})
if(d.data.body == "JSON property"){throw error("explicit JSON") }''')

    def test_connection_error_redaction(self):
        with socket.socket() as unused:
            unused.bind(('127.0.0.1',0))
            port=unused.getsockname()[1]
        output=self.flow(f'''tenta {{va a = aguarda api.get("http://127.0.0.1:{port}/?token=SECRET_TOKEN");throw error("no refusal")}} pegar(e){{
if(e.type!="ApiConnectionError"){{throw error("connection category")}} mostrar(e);mostrar(e.url)}}''')
        self.assertNotIn('SECRET_TOKEN', output)

    def test_redirect_loop_and_origin_boundary(self):
        self.flow('''tenta {va r = aguarda api.get("BASE/loop",{maxRedirects:2});throw error("no loop limit")} pegar(e){if(e.type!="ApiConnectionError"){throw error("loop error")}}
tenta {va r = aguarda api.get("BASE/cross",{headers:{"X-Api-Key":"secret"}});throw error("cross origin allowed")} pegar(e){if(e.type!="ApiConnectionError"){throw error("origin error")}}''')

    def test_json_serialization_guards_and_body_limit(self):
        self.flow('''import #json
va c = api("BASE/echo")
tenta {json.stringify(c);throw error("client JSON allowed")} pegar(e){if(e.type!="ApiBodyError"){throw error("client serialization")}}
va req = c.get()
tenta {json.stringify(req);throw error("request JSON allowed")} pegar(e){if(e.type!="ApiBodyError"){throw error("request serialization")}}
va res = aguarda req
tenta {json.stringify(res);throw error("response JSON allowed")} pegar(e){if(e.type!="ApiBodyError"){throw error("response serialization")}}
tenta {c.post(func(){});throw error("function body allowed")} pegar(e){if(e.type!="ApiBodyError"){throw error("body type")}}
tenta {c.post("",{name:"large"},{maxRequestBytes:2});throw error("body limit missing")} pegar(e){if(e.type!="ApiBodyError"){throw error("body size")}}''')

    def test_local_tls_certificate_rejected(self):
        openssl=Path('C:/msys64/ucrt64/bin/openssl.exe')
        self.assertTrue(openssl.is_file(),'Configured toolchain must supply openssl for local TLS fixture')
        with tempfile.TemporaryDirectory(prefix='jls-tls-') as temp:
            cert,key=Path(temp)/'cert.pem',Path(temp)/'key.pem'
            generated=subprocess.run([str(openssl),'req','-x509','-newkey','rsa:2048','-nodes','-days','1',
                '-subj','/CN=localhost','-keyout',str(key),'-out',str(cert)],capture_output=True,timeout=20)
            self.assertEqual(generated.returncode,0,generated.stderr)
            context=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(cert,key)
            server=ThreadingHTTPServer(('127.0.0.1',0),Handler)
            server.socket=context.wrap_socket(server.socket,server_side=True)
            worker=threading.Thread(target=server.serve_forever,daemon=True);worker.start()
            try:
                self.flow(f'''tenta {{va r = aguarda api.get("https://127.0.0.1:{server.server_port}/echo");throw error("untrusted TLS allowed")}} pegar(e) {{
if(e.type!="ApiTlsError"){{throw error("TLS category")}}}}''')
            finally:
                server.shutdown();server.server_close();worker.join()

    def test_examples_with_real_http(self):
        for name in ['native_get','native_post','native_pipeline','native_async','native_errors','native_config']:
            with self.subTest(example=name):
                code=(ROOT/'examples/api'/f'{name}.jls').read_text(encoding='utf-8')
                self.run_code(code.replace('http://127.0.0.1:8787',self.base)+'\nmostrar("PASS")')

    def test_jls_server_client_interoperability(self):
        with socket.socket() as reserve:
            reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
        code=(ROOT/'examples/api/native_server.jls').read_text(encoding='utf-8').replace('8787',str(port))
        code=code.replace('app.listen()', 'app.get("/stop",func(req,res){res.json({stopped:true});app.stop()})\napp.listen()')
        with tempfile.TemporaryDirectory(prefix='jls-interop-') as temp:
            fixture=Path(temp)/'server.jls';fixture.write_text(code,encoding='utf-8')
            process=subprocess.Popen([str(EXE),'run',str(fixture)],cwd=ROOT,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                env=dict(os.environ,JLS_NO_UPDATE_CHECK='1'))
            try:
                deadline=time.monotonic()+10
                while True:
                    if process.poll() is not None:self.fail(process.stdout.read().decode(errors='replace'))
                    try:
                        with socket.create_connection(('127.0.0.1',port),timeout=.1):break
                    except OSError:
                        if time.monotonic()>deadline:self.fail('Real JLScript server did not listen')
                        time.sleep(.03)
                self.flow(f'''va a = aguarda api.get("http://127.0.0.1:{port}/users")
if(a.data[0].nome!="Lucas"){{throw error("JL GET interop")}}
va b = aguarda api.post("http://127.0.0.1:{port}/users",{{nome:"Novo",email:"local@example.test"}})
if(b.status!=201 || b.data.nome!="Novo"){{throw error("JL POST interop")}}
va stop = aguarda api.get("http://127.0.0.1:{port}/stop")''')
                self.assertEqual(process.wait(timeout=5),0)
            finally:
                if process.poll() is None:process.terminate();process.wait(timeout=5)
                process.stdout.close()


if __name__ == '__main__':
    unittest.main(verbosity=2)
