"""Part 7/8 regressions: real interpreter, local SQL/SMTP and a compiled ADB fixture."""
import contextlib
from email import policy
from email.parser import BytesParser
import hashlib
import json
import os
from pathlib import Path
import socket
import socketserver
import subprocess
import tempfile
import threading
import time
import unittest

ROOT=Path(__file__).resolve().parents[3]
EXE=Path(os.environ.get('JLS_TEST_EXE',ROOT/'build/jls.exe'))
ADB=Path(os.environ.get('JLS_TEST_ADB',ROOT/'build/jls_adb_fixture.exe'))
def q(value):return json.dumps(str(value),ensure_ascii=False)

class SMTP(socketserver.StreamRequestHandler):
    def handle(self):
        self.wfile.write(b'220 local.test ESMTP\r\n');data=False;payload=bytearray()
        while True:
            line=self.rfile.readline(65536)
            if not line:return
            if data:
                if line==b'.\r\n':
                    self.server.messages.append(bytes(payload));self.wfile.write(b'250 accepted\r\n');data=False
                else:payload.extend(line[1:] if line.startswith(b'..') else line)
                continue
            command=line.decode('ascii',errors='replace').strip()
            if command.startswith(('EHLO','HELO')):self.wfile.write(b'250-local.test\r\n250-8BITMIME\r\n250 AUTH PLAIN\r\n')
            elif command.startswith('AUTH'):self.wfile.write(b'535 rejected\r\n' if self.server.reject_auth else b'235 authenticated\r\n')
            elif command.startswith('RCPT TO:'):self.server.recipients.append(command);self.wfile.write(b'250 recipient\r\n')
            elif command.startswith('MAIL FROM:'):self.wfile.write(b'250 sender\r\n')
            elif command=='DATA':data=True;self.wfile.write(b'354 data\r\n')
            elif command=='STARTTLS':self.wfile.write(b'454 TLS not available\r\n')
            elif command=='QUIT':self.wfile.write(b'221 bye\r\n');return
            else:self.wfile.write(b'250 ok\r\n')
class SMTPServer(socketserver.ThreadingTCPServer):
    allow_reuse_address=True
    daemon_threads=True
@contextlib.contextmanager
def smtp(reject=False):
    server=SMTPServer(('127.0.0.1',0),SMTP);server.messages=[];server.recipients=[];server.reject_auth=reject
    worker=threading.Thread(target=server.serve_forever,daemon=True);worker.start()
    try:yield server
    finally:server.shutdown();server.server_close();worker.join(3)

class Part78(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix='jls-part78-');self.addCleanup(self.temp.cleanup);self.work=Path(self.temp.name)
        self.config=self.work/'adb.txt';self.config.write_text('state=connected\n',encoding='utf8');self.log=self.work/'adb.log'
        self.env=os.environ|{'JLS_NO_UPDATE_CHECK':'1','JLS_CONFIG_PATH':str(self.work/'config'),'JLS_ADB_PATH':str(ADB),'JLS_ADB_FIXTURE_FILE':str(self.config),'JLS_ADB_FIXTURE_LOG':str(self.log),'JLS_MAX_THREADS':'2','JLS_THREAD_QUEUE_LIMIT':'1024'}
    def execute(self,code,ok=True,timeout=20):
        script=self.work/'case.jls';script.write_text(code,encoding='utf8')
        p=subprocess.run([str(EXE),'--no-color','run',str(script)],cwd=self.work,env=self.env,text=True,encoding='utf8',capture_output=True,timeout=timeout)
        self.assertEqual(p.returncode,0 if ok else 1,p.stdout+p.stderr)
        if not ok:self.assertNotIn('JL010',p.stdout+p.stderr)
        return p.stdout if ok else p.stdout+p.stderr
    def test_connector_callable_and_namespace_usb(self):
        out=self.execute('import #connector\nshow(connector.usb().state())\nshow(connector.usb.connect().state())\nva usb=connector.usb\nshow(usb().state())\nshow(usb.list()[0].id)')
        self.assertEqual(out.splitlines(),['connected','connected','connected','SERIAL123'])
    def test_connector_tcp_legacy_and_namespace(self):
        with socket.socket() as server:
            server.bind(('127.0.0.1',0));server.listen(8);port=server.getsockname()[1]
            out=self.execute(f'import #connector\nva old=connector.ip("127.0.0.1",{port})\nva current=connector.ip.connect(address:"127.0.0.1",port:{port})\nshow(old.connected())\nshow(current.connected())\nold.close()\ncurrent.close()')
            self.assertEqual(out.splitlines(),['true','true'])
    def test_connector_namespace_adb_and_pair_aliases(self):
        out=self.execute('import #connector\nshow(connector.ip.adb("127.0.0.1",5555).state())\nshow(connector.ip.conectarAdb("127.0.0.1",5555).state())\nshow(connector.ip.pair("127.0.0.1",5556,"123456").paired)')
        self.assertEqual(out.splitlines(),['connected','connected','true'])
    def test_connector_closed_state_is_terminal(self):
        out=self.execute('import #connector\nva c=connector.usb()\nc.close()\nc.disconnect()\nshow(c.state())\nshow(c.connected())\nshow(c.error())\nshow(c.capabilities())')
        self.assertEqual(out.splitlines(),['closed','false','null','[]'])
    def test_connector_unauthorized_can_recover_capabilities(self):
        self.config.write_text('state=unauthorized\n',encoding='utf8')
        out=self.execute(f'import [#connector,#fs]\nva c=connector.usb()\nshow(c.state())\nshow(c.error())\nfs.write({q(self.config)},"state=connected\\n")\nshow(c.state())\nshow(c.error())\nshow(c.capabilities())')
        self.assertEqual(out.splitlines()[:5],['unauthorized','unauthorized','connected','null','[adb_autorizado, mobile_android, informacoes]'])
    def test_connector_missing_adb_consistent_state(self):
        self.env['JLS_ADB_PATH']=str(self.work/'missing.exe')
        out=self.execute('import #connector\nshow(connector.usb().state())\nshow(connector.adb("127.0.0.1",5555).state())')
        self.assertEqual(out.splitlines(),['unavailable','unavailable'])
    def test_connector_timeout_and_invalid_pair_number(self):
        self.config.write_text('state=timeout\n',encoding='utf8')
        self.assertEqual(self.execute('import #connector\nshow(connector.adb("127.0.0.1",5555,{timeout:30}).state())').strip(),'timeout')
        self.execute('import #connector\nconnector.adbPair("127.0.0.1",5555,1e100)',False)
    def test_connector_offline_and_mobile_errors(self):
        for state in ('unauthorized','offline','disconnected'):
            with self.subTest(state=state):
                self.config.write_text('state='+state+'\n',encoding='utf8')
                out=self.execute('import [#connector,#mobile]\nmobile.connect(connector.usb())',False)
                self.assertIn('JL701',out)
    def test_thread_false_null_and_structured_timeout(self):
        out=self.execute('''import #thread
va a=thread.create(func(){return false})
va b=thread.create(func(){return null})
show(a.waitResult().completed)
show(a.waitResult().value)
show(b.esperarResultado().completed)
show(b.waitResult().value)
va slow=thread.create(func(){wait(80 ms);return 7})
show(slow.waitResult(0).timeout)
show(slow.waitResult(1000).value)
''')
        self.assertEqual(out.splitlines(),['true','false','true','null','true','7'])
    def test_thread_callback_error_is_not_timeout(self):
        out=self.execute('import #thread\nva t=thread.create(func(){return missing})\nva r=t.waitResult()\nshow(r.failed)\nshow(r.timeout)\nshow(r.completed)\nshow(r.error)')
        self.assertEqual(out.splitlines()[:3],['true','false','false']);self.assertIn('missing',out)
    def test_thread_cooperative_cancel_wait_and_loop(self):
        for body in ('wait(100000 ms)','while(true) {}'):
            with self.subTest(body=body):
                start=time.monotonic()
                out=self.execute(f'import #thread\nva t=thread.create(func(){{{body}}})\nt.start()\nwait(20 ms)\nt.cancel()\nva r=t.waitResult(1000)\nshow(r.cancelled)\nshow(r.timeout)')
                self.assertEqual(out.splitlines(),['true','false']);self.assertLess(time.monotonic()-start,4)
    def test_thread_cancel_before_start(self):
        self.assertEqual(self.execute('import #thread\nva t=thread.create(func(){return "BAD"})\nshow(t.cancel())\nshow(t.waitResult().cancelled)').splitlines(),['true','true'])
    def test_thread_many_jobs_and_nested_wait(self):
        declarations='\n'.join(f'va t{i}=thread.create(func(){{wait(5 ms);return 7}})' for i in range(40))
        names=','.join(f't{i}' for i in range(40))
        out=self.execute(f'import #thread\n{declarations}\nshow(thread.run([{names}]).tamanho())\nva nested=thread.create(func(){{import #thread;va child=thread.create(func(){{return 9}});return child.wait()}})\nshow(nested.wait())')
        self.assertEqual(out.splitlines(),['40','9'])
    def test_thread_destructor_drains_short_callback_before_cancelling(self):
        result=self.work/'worker-finished.txt'
        out=self.execute(f'import #fs\nfunc start(){{import #thread;va t=thread.create(func(){{import #fs;wait(50 ms);fs.write({q(result)},"FINISHED")}});t.start()}}\nstart()\nshow(fs.read({q(result)}))')
        self.assertEqual(out.strip(),'FINISHED')
    def test_thread_destructor_cooperates_before_parent_ast_is_freed(self):
        out=self.execute('import #thread\nfunc work(){va t=thread.create(func(){while(true) {}});t.start()}\nwork()\nshow("DONE")',timeout=8)
        self.assertEqual(out.strip(),'DONE')
    def test_thread_duplicate_batch_does_not_start_anything(self):
        out=self.execute('import #thread\nva t=thread.create(func(){return 7})\ntry {thread.run([t,t])} catch(e) {show(t.active);show(t.finished)}')
        self.assertEqual(out.splitlines(),['false','false'])
    def test_thread_transfer_result_rejects_unsafe_handles(self):
        for body in ('import #log;return log','return func(){return 1}', 'import #database;return database.sqlite(":memory:")'):
            with self.subTest(body=body):
                out=self.execute(f'import #thread\nva t=thread.create(func(){{{body}}})\nva r=t.waitResult()\nshow(r.failed)\nshow(r.error)')
                self.assertEqual(out.splitlines()[0],'true');self.assertIn('ThreadTransferError',out)
        out=self.execute('import #thread\nva t=thread.create(func(){import #database;return {n:database.int64("9223372036854775807"),items:[1,2]}})\nva r=t.wait()\nshow(r.n)\nshow(r.items[0])')
        self.assertEqual(out.splitlines(),['9223372036854775807','1'])
    def test_thread_queue_limit_is_typed_and_cancellable(self):
        self.env['JLS_MAX_THREADS']='1';self.env['JLS_THREAD_QUEUE_LIMIT']='1'
        out=self.execute('import #thread\nva a=thread.create(func(){wait(10000 ms)})\na.start()\nwait(30 ms)\nva b=thread.create(func(){return 2})\nb.start()\nva c=thread.create(func(){return 3})\ntry {c.start()} catch(e) {show(e.message)}\na.cancel()\nb.cancel()\nshow(a.waitResult().cancelled)')
        self.assertIn('ThreadLimitError',out);self.assertTrue(out.strip().endswith('true'))
    def test_database_integer_boundaries_and_exact_bind(self):
        values=['2147483647','2147483648','9007199254740991','9007199254740992','9223372036854775807']
        calls='\n'.join(f'show(db.queryOne("SELECT ? AS n",[database.int64("{v}")]).n)' for v in values)
        out=self.execute(f'import #database\nva db=database.sqlite(":memory:")\n{calls}\nshow(db.queryOne("SELECT ? = ? AS same",[database.int64("9223372036854775807"),database.int64("9223372036854775807")]).same)\ndb.close()')
        self.assertEqual(out.splitlines(),values+['1'])
    def test_database_int64_json_comparison_and_lossy_number_rejected(self):
        out=self.execute('import #database\nva n=database.int64("9223372036854775807")\nshow(n.equals(database.inteiro64("9223372036854775807")))\nshow(n.compare(database.int64("9007199254740992")))')
        self.assertEqual(out.splitlines(),['true','1'])
        encoded=self.execute('import [#database,#json]\nshow(json.stringify(database.int64("9223372036854775807")))')
        self.assertEqual(json.loads(encoded),{'$int64':'9223372036854775807'})
        self.execute('import #database\ndatabase.int64("9223372036854775807").toNumber()',False)
        self.execute('import #database\nva db=database.sqlite(":memory:")\ndb.query("SELECT ?",[9007199254740992])',False)
    def test_database_transaction_failure_rolls_back(self):
        out=self.execute('''import #database
va db=database.sqlite(":memory:")
db.execute("CREATE TABLE records(n INTEGER UNIQUE)")
db.begin()
db.execute("INSERT INTO records VALUES(?)",[1])
try {db.execute("INSERT INTO records VALUES(?)",[1])} catch(e) {show(e.code)}
show(db.queryOne("SELECT COUNT(*) AS n FROM records").n)
db.begin()
db.execute("INSERT INTO records VALUES(?)",[2])
db.commit()
show(db.queryOne("SELECT COUNT(*) AS n FROM records").n)
db.close()
''')
        self.assertEqual(out.splitlines()[-2:],['0','1'])
    def test_database_failed_commit_rolls_back(self):
        out=self.execute('import #database\nva d=database.sqlite(":memory:")\nd.execute("PRAGMA foreign_keys=ON")\nd.execute("CREATE TABLE p(id INTEGER PRIMARY KEY)")\nd.execute("CREATE TABLE c(id INTEGER REFERENCES p(id) DEFERRABLE INITIALLY DEFERRED)")\nd.begin()\nd.execute("INSERT INTO c VALUES(?)",[9])\ntry {d.commit()} catch(e) {show(e.code)}\nshow(d.queryOne("SELECT COUNT(*) AS n FROM c").n)\nd.begin()\nd.execute("INSERT INTO p VALUES(?)",[9])\nd.execute("INSERT INTO c VALUES(?)",[9])\nd.commit()\nshow(d.queryOne("SELECT COUNT(*) AS n FROM c").n)')
        self.assertEqual(out.splitlines()[-2:],['0','1'])
    def test_test_sessions_are_isolated_between_workers(self):
        out=self.execute('import [#thread,#test]\ntest("parent",func(){test.equal(1,1)})\nva t=thread.create(func(){import #test;test("child",func(){test.equal(2,2)});return test.report().passed})\nshow(t.wait())\nshow(test.report().passed)')
        self.assertEqual(out.splitlines()[-2:],['1','1'])
    def test_database_binary_null_sql_validation_and_reopen(self):
        file=self.work/'ação.db'
        out=self.execute(f'''import [#database,#crypto]
va d=database.sqlite({q(file)})
d.execute("CREATE TABLE v(b BLOB, n TEXT)")
d.execute("INSERT INTO v VALUES(?,?)",[crypto.base64.decodeBytes("AAE="),null])
show(d.queryOne("SELECT b,n FROM v").b.toHex())
show(d.queryOne("SELECT b,n FROM v").n)
d.close()
va reopened=database.sqlite({q(file)})
show(reopened.queryOne("SELECT COUNT(*) AS n FROM v").n)
reopened.close()
''')
        self.assertEqual(out.splitlines(),['0001','null','1'])
        self.execute('import #database\nva d=database.sqlite(":memory:")\nd.execute("SELECT 1; DROP TABLE x")',False)
    def test_log_redacts_nested_fields_and_credentials(self):
        out=self.execute('import #log\nlog.format("json")\nlog.info("postgresql://user:SYNTHETIC@localhost/db?token=SECRET",{password:"HIDDEN",nested:{api_key:"PRIVATE",safe:"yes"},authorization:"Bearer BAD"})')
        data=json.loads(out);self.assertNotIn('SYNTHETIC',out);self.assertNotIn('SECRET',out);self.assertNotIn('PRIVATE',out);self.assertNotIn('HIDDEN',out);self.assertNotIn('Bearer BAD',out)
        self.assertEqual(data['contexto']['nested']['safe'],'yes');self.assertTrue(data['tempo'].endswith('Z'))
    def test_log_rotation_retention_unicode_and_no_overwrite(self):
        file=self.work/'ação.log'
        code=f'import #log\nlog.configurar({{arquivo:{q(file)},formato:"json",tamanhoMaximo:250,arquivosMaximos:2}})\n'
        code+='\n'.join(f'log.info("event-{i}",{{n:{i}}})' for i in range(12))
        self.execute(code)
        folder=Path(str(file)+'.jls-rotation');archives=list(folder.glob('jls-*.log'))
        self.assertLessEqual(len(archives),2)
        for path in [file,*archives]:
            self.assertLessEqual(path.stat().st_size,250)
            for line in path.read_text(encoding='utf8').splitlines():json.loads(line)
        foreign=self.work/'foreign.log';foreign.write_text('KEEP',encoding='utf8');Path(str(foreign)+'.jls-rotation').mkdir()
        self.execute(f'import #log\nlog.configure({{file:{q(foreign)},maxSize:5}})\nlog.info("a long event")',False)
        self.assertEqual(foreign.read_text(encoding='utf8'),'KEEP')
    def test_log_invalid_config_preserves_previous_destination(self):
        file=self.work/'good.log';bad=self.work/'missing'/'bad.log'
        out=self.execute(f'import #log\nlog.file({q(file)})\ntry {{log.file({q(bad)})}} catch(e) {{show(e.code)}}\nlog.info("PRESERVED")')
        self.assertIn('PRESERVED',file.read_text(encoding='utf8'));self.assertFalse(bad.exists())
    def test_test_error_code_and_category_matching(self):
        self.execute('import #test\ntest.erro(func(){show(missing)},"JL001")\ntest.throws(func(){show(missing)},{code:"JL001",category:"legacy"})')
        self.execute('import #test\ntest.erro(func(){show(missing)},"JL004")',False)
        self.execute('import #test\ntest.erro(func(){return 7})',False)
    def test_test_structural_assertions_and_differences(self):
        self.execute('import #test\ntest.equal({a:[1,{b:2}]},{a:[1,{b:2}]})\ntest.contains([{n:2}],{n:2})')
        out=self.execute('import #test\ntest.equal({a:[1,{b:2}]},{a:[1,{b:3}]})',False)
        self.assertIn('$.a[1].b',out)
    def test_test_async_failure_and_timeout_are_not_approved(self):
        out=self.execute('''import #test
test.configure({format:"json",timeout:100})
test("async failure",async func(){wait(5 ms);test.equal(1,2)})
test("timeout",func(){while(true){}})
show(test.report())
''')
        data=json.loads(out);self.assertEqual(data['failed'],2);self.assertEqual(data['passed'],0)
        self.assertIn('TestTimeoutError',data['tests'][1]['message'])
    def test_test_cli_filter_group_json_and_exit_codes(self):
        folder=self.work/'tests';folder.mkdir()
        (folder/'sample.test.jls').write_text('import #test\ntest("selected",func(){test.equal(1,1)},{group:"unit"})\ntest("wrong",func(){test.equal(1,2)},{group:"other"})',encoding='utf8')
        def cli(*args):return subprocess.run([str(EXE),'--no-color','test',*args],cwd=self.work,env=self.env,capture_output=True,text=True,encoding='utf8',timeout=20)
        passed=cli('--group','unit','--json');self.assertEqual(passed.returncode,0,passed.stdout+passed.stderr)
        data=json.loads(passed.stdout);self.assertEqual((data['passed'],data['failed'],data['skipped']),(1,0,1))
        failed=cli('--filter','wrong','--json');self.assertEqual(failed.returncode,1,failed.stdout+failed.stderr);self.assertEqual(json.loads(failed.stdout)['failed'],1)
    def test_email_unicode_mime_recipients_cc_bcc_and_empty_attachment(self):
        empty=self.work/'vazio.txt';empty.write_bytes(b'');binary=self.work/'ação.bin';binary.write_bytes(bytes(range(256)))
        with smtp() as server:
            port=server.server_address[1]
            out=self.execute(f'import #email\nva client=email.smtp({{host:"127.0.0.1",port:{port},from:"sender@example.test",tls:false}})\nshow(client.send({{to:["a@example.test","b@example.test"],cc:"c@example.test",bcc:"hidden@example.test",subject:"Olá ação 😀",text:"Conteúdo real",html:"<b>Conteúdo real</b>",attachments:[{q(empty)},{q(binary)}]}}))')
            self.assertEqual(out.strip(),'true');self.assertEqual(len(server.messages),1);self.assertEqual(len(server.recipients),4)
            message=BytesParser(policy=policy.default).parsebytes(server.messages[0]);self.assertEqual(str(message['Subject']),'Olá ação 😀');self.assertIsNone(message['Bcc'])
            parts=list(message.iter_attachments());self.assertEqual([p.get_payload(decode=True) for p in parts],[b'',bytes(range(256))])
            self.assertEqual(message.get_body(preferencelist=('plain',)).get_content().strip(),'Conteúdo real')
    def test_email_injection_invalid_address_port_host_and_missing_attachment(self):
        for config in ('{host:"127.0.0.1",from:"bad",tls:false}','{host:"127.0.0.1",port:1.5,from:"s@example.test",tls:false}','{host:"127.0.0.1/path",from:"s@example.test",tls:false}'):
            self.execute('import #email\nemail.smtp('+config+')',False)
        with smtp() as server:
            prefix=f'import #email\nva c=email.smtp({{host:"127.0.0.1",port:{server.server_address[1]},from:"s@example.test",tls:false}})\n'
            for payload in ('{to:"a@example.test\\r\\nBcc: stolen@example.test",subject:"x",text:"x"}','{to:"a@example.test",subject:"x\\nInjected: yes",text:"x"}','{to:"a@example.test",subject:"x",text:"x",attachments:["missing.bin"]}'):
                self.execute(prefix+'c.send('+payload+')',False)
            self.assertEqual(server.messages,[])
    def test_email_authentication_error_does_not_expose_credentials(self):
        self.env["JLS_SMTP_USER"]="SYNTHETIC-USER";self.env["JLS_SMTP_PASSWORD"]="SYNTHETIC-PASSWORD"
        with smtp(reject=True) as server:
            out=self.execute(f'import [#email,#env]\nva c=email.smtp({{host:"127.0.0.1",port:{server.server_address[1]},from:"s@example.test",username:env.get("JLS_SMTP_USER"),password:env.get("JLS_SMTP_PASSWORD"),tls:false}})\nc.send({{to:"a@example.test",subject:"x",text:"x"}})',False)
            self.assertNotIn('SYNTHETIC-PASSWORD',out);self.assertNotIn('SYNTHETIC-USER',out);self.assertIn('SmtpAuthenticationError',out)
    def test_email_tls_is_required_and_unavailable_server_is_typed(self):
        with smtp() as server:
            self.execute(f'import #email\nva c=email.smtp({{host:"127.0.0.1",port:{server.server_address[1]},from:"s@example.test",timeout:500}})\nc.send({{to:"a@example.test",subject:"x",text:"x"}})',False)
            self.assertEqual(server.messages,[])
    def test_mobile_aliases_negative_temperature_and_query_cache(self):
        out=self.execute('import [#connector,#mobile]\nva phone=mobile.connect(connector.usb())\nshow(phone.brand())\nshow(phone.marca())\nshow(phone.battery().temperature)\nshow(phone.storage().usada)\nshow(phone.memory().usado)\nphone.refresh()\nshow(phone.brand())')
        self.assertEqual(out.splitlines(),['FixtureBrand','FixtureBrand','-5','409600','409600','FixtureBrand'])
        calls=self.log.read_text(encoding='utf8').splitlines();self.assertEqual(sum('ro.product.manufacturer' in line for line in calls),2)
    def test_mobile_invalid_memory_and_overflow_are_typed(self):
        for value in ('2000','9999999999999999999999999999999999999999999999999999'):
            self.config.write_text('state=connected\navailable='+value+'\n',encoding='utf8')
            out=self.execute('import [#connector,#mobile]\nmobile.connect(connector.usb()).memory()',False)
            self.assertIn('JL701',out)
    def test_compiler_traversal_invalid_names_and_extensions(self):
        for name in ('../outside','C:/escape','CON','name with spaces'):
            self.execute(f'import #compiler\nva language=compiler.language({q(name)})\nlanguage.extension(".mini")\nlanguage.build()',False)
        self.assertFalse((self.work/'outside.jlc').exists())
        for ext in ('.../bad','.x/evil','.'):
            self.execute(f'import #compiler\nva language=compiler.language("Valid")\nlanguage.extension({q(ext)})\nlanguage.build()',False)
    def test_compiler_operator_validation_and_keyword_collision(self):
        for settings in ('precedence:1.5','precedence:9999999999999999999','associativity:"bad"'):
            self.execute(f'import #compiler\nva language=compiler.language("Valid")\nlanguage.extension(".mini")\nlanguage.operator("+",{settings})\nlanguage.build()',False)
        self.execute('import #compiler\nva language=compiler.language("Valid")\nlanguage.extension(".mini")\nlanguage.keyword("print",alias:"var")\nlanguage.build()',False)
    def test_compiler_aliases_build_overwrite_and_truthful_capabilities(self):
        out=self.execute('import #compiler\nva language=compiler.linguagem("Valid")\nlanguage.extensao(".mini")\nlanguage.construir()\nshow(language.status)\nlanguage.version("0.2.0")\nshow(language.status)\ntry {language.build()} catch(e) {show(e.code)}\nlanguage.build({overwrite:true})\nshow(language.capabilities().nativeExecutable)')
        self.assertEqual(out.splitlines(),['BUILT','CONFIGURING','JL013','false'])
        self.assertIn('0.2.0',(self.work/'.jls-languages/Valid.jlc').read_text(encoding='utf8'))
    def test_compiler_failed_build_preserves_previous_artifact(self):
        self.execute('import #compiler\nva language=compiler.create({name:"Valid",extension:".mini"})\nlanguage.build()')
        file=self.work/'.jls-languages/Valid.jlc';before=file.read_bytes()
        self.execute('import #compiler\nva language=compiler.criar({name:"Valid",extension:".mini"})\nlanguage.feature("classes")\nlanguage.build({overwrite:true})',False)
        self.assertEqual(file.read_bytes(),before)

if __name__=='__main__':unittest.main(verbosity=2)
