"""Official libraries: real files, clock, command callbacks and harmless processes."""
import ctypes
import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import queue
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get("JLS_TEST_EXE", ROOT / "build/jls.exe"))


def literal(value):
    return json.dumps(value, ensure_ascii=False)


class Libraries34(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="jls-libraries-34-")
        self.addCleanup(temporary.cleanup)
        self.work = Path(temporary.name)
        self.env = os.environ | {"JLS_NO_UPDATE_CHECK": "1", "PYTHONIOENCODING":"utf-8", "JLS_CONFIG_PATH": str(self.work / "config")}

    def execute(self, source, *, error=None, stdin=None, timeout=12):
        path = self.work / "app.jls"
        path.write_text(source, encoding="utf8")
        result = subprocess.run([str(EXE), "--no-color", "run", str(path)], cwd=self.work,
                                env=self.env, input=stdin, capture_output=True, text=True,
                                encoding="utf8", timeout=timeout)
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, 1 if error else 0, output)
        if error:
            self.assertIn(error, output)
            self.assertNotIn("JL010", output)
        return result

    def lines(self, source, expected):
        self.assertEqual(self.execute(source).stdout.splitlines(), expected)

    def test_fs_empty_and_physical_image_bytes(self):
        original = ROOT / "tests/assets/jlscript-vscode-real.png"
        shutil.copyfile(original, self.work / "imagem ação.png")
        self.lines('''import [#fs,#file as old]
fs.write("vazio.txt","")
mostrar(old.read("vazio.txt")=="")
va data=fs.lerBytes("imagem ação.png")
mostrar(fs.escreverBytes("cópia foto.png",data))
mostrar(fs.readBytes("vazio.txt").length)
''', ["true", "true", "0"])
        self.assertEqual(hashlib.sha256(original.read_bytes()).digest(),
                         hashlib.sha256((self.work / "cópia foto.png").read_bytes()).digest())

    def test_fs_failure_does_not_overwrite_destination(self):
        (self.work / "a.txt").write_text("NEW")
        (self.work / "b.txt").write_text("KEEP")
        self.execute('import #fs\nfs.copy("a.txt","b.txt")', error="FileExistsError")
        self.assertEqual((self.work / "b.txt").read_text(), "KEEP")
        self.execute('import #fs\nfs.read("missing.txt")', error="JL005")
        self.execute('import #fs\nfs.writeBytes("b.txt",[1,2])', error="JL013")
        self.assertEqual((self.work / "b.txt").read_text(), "KEEP")

    def test_recursive_deletion_is_explicit_on_legacy_names(self):
        for namespace in ("fs.folder", "fs.pasta", "system.folder", "system.pasta"):
            with self.subTest(namespace=namespace):
                target = self.work / "owned"
                target.mkdir(exist_ok=True)
                (target / "keep.txt").write_text("KEEP")
                self.execute(f'import #fs\n{namespace}.delete("owned")', error="JL")
                self.assertEqual((target / "keep.txt").read_text(), "KEEP")
                self.execute(f'import #fs\n{namespace}.delete("owned",{{recursive:true}})')
                self.assertFalse(target.exists())

    @unittest.skipUnless(os.name == "nt", "Windows watcher/handle accounting")
    def test_watch_stop_releases_os_handles_immediately(self):
        (self.work / "watched").mkdir()
        source = self.work / "watch.jls"
        source.write_text('''import #fs
mostrar("BASE")
mostrar(chat(""))
for(va i=0;i<24;i++){
 va watcher=fs.watch("watched",func(event){})
 watcher.stop()
 watcher.stop()
}
mostrar("AFTER")
mostrar(chat(""))
''', encoding="utf8")
        child = subprocess.Popen([str(EXE), "--no-color", "run", str(source)], cwd=self.work,
                                 env=self.env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                 stderr=subprocess.PIPE, text=True, encoding="utf8", bufsize=1)
        lines = queue.Queue()
        reader = threading.Thread(target=lambda: [lines.put(line.strip()) for line in child.stdout], daemon=True)
        reader.start()
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.OpenProcess.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32]
        kernel.OpenProcess.restype = ctypes.c_void_p
        kernel.GetProcessHandleCount.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32)]
        kernel.CloseHandle.argtypes = [ctypes.c_void_p]
        handle = kernel.OpenProcess(0x1000, False, child.pid)
        self.assertTrue(handle)
        def wait_for(value):
            deadline = time.monotonic()+8
            while time.monotonic() < deadline:
                if lines.get(timeout=max(0.01,deadline-time.monotonic())) == value:
                    return
            self.fail("Missing watcher stage: "+value)
        def count():
            value = ctypes.c_uint32()
            self.assertTrue(kernel.GetProcessHandleCount(handle, ctypes.byref(value)))
            return value.value
        try:
            wait_for("BASE")
            before = count()
            child.stdin.write("continue\n"); child.stdin.flush()
            wait_for("AFTER")
            after = count()
            self.assertLessEqual(after-before, 4, f"Leaked handles: before={before}, after={after}")
            child.stdin.write("finish\n"); child.stdin.flush()
            child.wait(timeout=8)
            self.assertEqual(child.returncode, 0, child.stderr.read())
        finally:
            kernel.CloseHandle(handle)
            if child.poll() is None:
                child.kill(); child.wait(timeout=5)
            child.stdin.close(); child.stdout.close(); child.stderr.close()
            reader.join(timeout=2)

    def test_json_rejects_unescaped_controls_and_preserves_escaped_controls(self):
        for value in ("\n", "\t", "\x00", "\x1f"):
            with self.subTest(value=repr(value)):
                invalid = '{"x":"a'+value+'b"}'
                (self.work / "invalid.json").write_text(invalid,encoding="utf8")
                self.lines('import [#fs,#json]\nmostrar(json.valido(fs.read("invalid.json")))', ["false"])
                self.execute('import [#fs,#json]\njson.ler(fs.read("invalid.json"))', error="JL013")
        encoded = json.dumps({"x":"a\n\t\x00b"}, ensure_ascii=False)
        result = self.execute(f'import #json\nmostrar(json.texto(json.ler({literal(encoded)})))')
        self.assertEqual(json.loads(result.stdout), {"x":"a\n\t\x00b"})

    def test_json_validation_shape_null_paths_and_unicode(self):
        self.lines('''import #json
va result=json.validar("{\n bad}")
mostrar(result.valido)
mostrar(result.linha)
mostrar(result.coluna>0)
mostrar(json.validate("null"))
mostrar(json.validation("null").valid)
va data=json.read("{\\\"n\\\":null,\\\"a\\\":{\\\"nome\\\":\\\"ação 😀\\\"}}")
mostrar(json.has(data,"n"))
mostrar(json.get(data,"n"))
json.set(data,"a.nome","João")
mostrar(json.get(data,"a.nome"))
mostrar(json.remove(data,"a.nome"))
mostrar(json.has(data,"a.nome"))
''', ["false","2","true","true","true","true","null","João","true","false"])
        self.execute('import #json\njson.set({},"a..b",1)', error="ObjectPathError")
        self.execute('import #json\njson.read("\\\"\\\\uD800\\\"")', error="JL013")

    def test_json_serialization_rejects_invalid_utf8(self):
        (self.work / "bad.bin").write_bytes(b"\xff")
        self.execute('import [#fs,#json]\nva bad=fs.read("bad.bin")\njson.texto({value:bad})', error="JL004")

    def test_json_large_decimals_empty_and_sorted_roundtrip(self):
        for value in (None, [], {}, [True,False,None], {"ação":[1.25,1e-200,9007199254740991]}):
            text = json.dumps(value,ensure_ascii=False,separators=(",",":"))
            result = self.execute(f'import #json\nmostrar(json.texto(json.ler({literal(text)}),{{sortKeys:true,pretty:true}}))')
            self.assertEqual(json.loads(result.stdout),value)
        for text in ("1e9999", "01", "[1,]", '{"x":"\\uDC00"}'):
            self.lines(f'import #json\nmostrar(json.isValid({literal(text)}))',["false"])

    def test_cli_flags_defaults_negative_positionals_and_exit_results(self):
        self.lines('''import #cli
va app=cli.criar({nome:"audit"})
va cmd=app.command({name:"go",aliases:["g"]})
cmd.arg("amount",{type:"float",required:true})
cmd.flag("active",{defaultValue:true,alias:"-a"})
cmd.action(func(ctx){mostrar(ctx.args.amount);mostrar(ctx.flags.active);return 7})
mostrar(app.iniciar(["g","-.5"]))
mostrar(app.executar(["go","-2","--active=false"]))
''',["-0.5","true","7","-2","false","7"])

    def test_cli_async_exit_code(self):
        self.lines('''import #cli
va app=cli.create("audit")
va cmd=app.command({name:"go"})
cmd.action(async func(ctx){return 9})
mostrar(app.run(["go"]))
''',["9"])

    def test_cli_duplicate_reserved_aliases_and_integer_precision(self):
        for code in (
            'app.flag("one",{alias:"-x"});app.flag("two",{alias:"-x"})',
            'app.flag("help",{})',
            'app.command({name:"go",aliases:["--help"]})',
            'va cmd=app.command({name:"go"});cmd.option("x",{defaultValue:1,valorPadrao:2})',
            'va cmd=app.command({name:"go"});cmd.option("x",{type:"int"});app.run(["go","--x","9007199254740993"])',
        ):
            with self.subTest(code=code):
                self.execute('import #cli\nva app=cli.create("audit")\n'+code,error="cli:")

    def test_cli_callbacks_receive_real_values_and_errors_propagate(self):
        self.lines('''import #cli
va app=cli.create("audit")
va cmd=app.command({name:"copy",description:"Copia real"})
cmd.arg("source",{required:true})
cmd.option("count",{alias:"-c",type:"int",defaultValue:2})
cmd.action(func(ctx){mostrar(ctx.args.source);mostrar(ctx.options.count)})
mostrar(app.start(["copy","ação.txt","-c=3"]))
''',["ação.txt","3","0"])
        self.execute('''import #cli
va app=cli.create("audit")
va cmd=app.command({name:"go"})
cmd.action(func(ctx){throw "callback failed"})
app.run(["go"])
''',error="callback failed")

    def test_cli_progress_large_values_and_unicode_table(self):
        result = self.execute('''import #cli
va large="1e308".toFloat()
va progress=cli.progress(large)
progress.update(large)
progress.finish()
cli.table([{nome:"ação 😀",valor:1},{nome:"João",extra:null}])
''')
        self.assertEqual(result.stdout.count("100%"),2)
        self.assertIn("ação 😀",result.stdout)
        self.assertNotIn("-214748",result.stdout)

    def test_math_mandatory_stored_subtraction_and_scalar_overloads(self):
        self.lines('''import #math
va resultado=math.subtrair(10,2)
mostrar(resultado)
mostrar(math.subtract(10,2))
mostrar(math.somar(10,2))
mostrar(math.add(10,2))
mostrar(math.multiplicar(10,2))
mostrar(math.multiply(10,2))
''',["8","8","12","12","20","20"])

    def test_math_domain_overflow_and_random_range(self):
        for expression in ('math.log(0)','math.log10(-1)','math.asin(2)','math.acos(-2)',
                           'math.exp(10000)','math.decimal(3,1)','math.product([huge,huge])'):
            with self.subTest(expression=expression):
                self.execute('import #math\nva huge="1e308".toFloat()\n'+expression,error="JL013")
        self.lines('import #math\nmostrar(math.decimal(2,2))\nmostrar(math.determinant([[1,2],[2,4]]))',["2","0"])

    def test_math_numerical_stability(self):
        output = self.execute('''import #math
va huge="1e308".toFloat()
va tiny="1e-14".toFloat()
mostrar(math.mean([huge,huge]))
mostrar(math.median([huge,huge]))
mostrar(math.standardDeviation([-huge,huge]))
mostrar(math.normalize([huge,huge]))
mostrar(math.inverse([[tiny,0],[0,2*tiny]]))
mostrar(math.mode([1,2,2,1]))
mostrar(math.cross([huge,huge,huge],[huge,huge,huge]))
''').stdout.splitlines()
        self.assertEqual([float(x) for x in output[:3]],[1e308,1e308,1e308])
        for value in json.loads(output[3]):self.assertAlmostEqual(value,2**-0.5,places=12)
        self.assertEqual(json.loads(output[4]),[[1e14,0],[0,5e13]])
        self.assertEqual(output[5],"1")
        self.assertEqual(json.loads(output[6]),[0,0,0])

    def test_math_determinant_polynomial_path_and_dimensions(self):
        matrix = [[(i+1 if i==j else 2 if j>i else 0) for j in range(12)] for i in range(12)]
        result = self.execute('import #math\nmostrar(math.determinante('+json.dumps(matrix)+'))',timeout=5)
        self.assertEqual(float(result.stdout),479001600)
        for expression in ('math.multiply([[1,2]],[[1,2]])','math.inverse([[1,2],[2,4]])',
                           'math.determinant([[1,2,3],[4,5,6]])'):
            self.execute('import #math\nva huge="1e308".toFloat()\n'+expression,error="JL013")

    def test_time_real_clock_formatted_and_numeric_aliases(self):
        before = datetime.datetime.now()
        result = self.execute('''va data=tempo.agora()
mostrar(data.hora);mostrar(data.minuto);mostrar(data.segundo)
mostrar(tempo.agora(hr));mostrar(time.now(hr))
mostrar(tempo.formatarHora())
mostrar(time.formatHour("HH:mm:ss"))
mostrar(tempo.formatarHora("HH'h'mm'min'ss's'"))
''')
        after = datetime.datetime.now()
        values = result.stdout.splitlines()
        for value,maximum in zip(values[:3],(23,59,59)):
            self.assertTrue(value.isdigit() and 0<=int(value)<=maximum)
        self.assertTrue(all(int(value) in {before.hour,after.hour} for value in values[3:5]))
        candidates=set()
        point=before.replace(microsecond=0)
        while point<=after+datetime.timedelta(seconds=1):
            candidates.add(point.strftime("%Hh%Mmin%Ss"));point+=datetime.timedelta(seconds=1)
        self.assertIn(values[5],candidates);self.assertIn(values[7],candidates)
        self.assertRegex(values[6],r'^\d{2}:\d{2}:\d{2}$')

    def test_time_invalid_formats_and_callback_cancellation(self):
        for expression in ('tempo.formatarHora(1)','time.formatHour("YYYY")','tempo.formatarHora("HH\'x")'):
            self.execute(expression,error="JL013")
        self.lines('''va other=null
tempo.depois(0 ms,func(){other.cancelar();mostrar("first")})
other=time.after(0 ms,func(){mostrar("WRONG")})
wait(20 ms)
mostrar(other.ativo())
''',["first","false"])
        # The runtime drains active timers. Assert after the callback cancels
        # itself instead of prescribing how many ticks fit in 80 ms on Windows.
        self.lines('''va timer=null
va calls=0
timer=time.every(5 ms,func(){
    calls++
    if(calls==3){
        timer.cancel()
        mostrar(calls)
        mostrar(timer.active())
    }
})
''',["3","false"])

    def test_system_invalid_write_does_not_truncate(self):
        (self.work / "keep.txt").write_text("KEEP")
        self.execute('system.file.write("keep.txt",42)',error="JL")
        self.assertEqual((self.work / "keep.txt").read_text(),"KEEP")

    def test_system_unicode_and_shared_file_contract(self):
        self.lines('''import #fs
system.pasta.criar("pasta ação")
system.arquivo.escrever("pasta ação/coração.txt","Olá 😀")
mostrar(fs.read("pasta ação/coração.txt"))
mostrar(system.file.read("pasta ação/coração.txt"))
mostrar(system.arquivo.tamanho("pasta ação/coração.txt"))
mostrar(system.pasta.listar("pasta ação").get(0))
''',["Olá 😀","Olá 😀","9","coração.txt"])
        self.execute('system.file.read("missing.txt")',error="JL005")

    def test_system_os_process_and_host_architectures(self):
        result=self.execute('mostrar(system.os());mostrar(system.so());mostrar(system.architecture());mostrar(system.hostArchitecture());mostrar(system.arquiteturaMaquina())')
        values=result.stdout.splitlines()
        self.assertEqual(values[:2],["windows" if os.name=="nt" else "linux"]*2)
        self.assertIn(values[2],("x64","x86","arm64","arm"))
        self.assertEqual(values[3],values[4])
        expected={"amd64":"x64","x86_64":"x64","aarch64":"arm64"}.get(platform.machine().lower(),platform.machine().lower())
        self.assertEqual(values[3],expected)

    def test_process_explicit_shell_and_legacy_compatibility(self):
        result=self.execute('import #process\nva a=process.shell("echo SHELL_OK")\nmostrar(a.output.trim());mostrar(a.code)\nva b=process.run("echo LEGACY_OK")\nmostrar(b.output.trim())')
        self.assertEqual(result.stdout.splitlines(),["SHELL_OK","0","LEGACY_OK"])
        self.assertIn("obsoleto",result.stderr)

    @unittest.skipUnless(os.name == "nt", "cmd quoting is a Windows protocol")
    def test_process_shell_preserves_quoted_script_paths(self):
        directory=self.work / "tools with spaces"
        directory.mkdir()
        script=directory / "echo args.cmd"
        script.write_bytes(b'@echo off\r\necho %~1\r\nexit /b 7\r\n')
        command='"'+str(script)+'" "hello world"'
        for method in ("shell","comandoShell","run"):
            with self.subTest(method=method):
                result=self.execute('import #process\nva r=process.'+method+'('+literal(command)+')\nmostrar(r.output.trim());mostrar(r.error=="");mostrar(r.code)')
                self.assertEqual(result.stdout.splitlines(),["hello world","true","7"])

    @unittest.skipUnless(os.name == "nt", "Windows command interpreter lookup")
    def test_process_explicit_shell_uses_system_interpreter(self):
        # A local same-named file must not replace the system shell implicitly.
        (self.work / "cmd.exe").write_bytes(b"not an executable")
        self.lines('import #process\nva r=process.shell("echo SYSTEM_SHELL")\nmostrar(r.output.trim());mostrar(r.code)',["SYSTEM_SHELL","0"])

    @unittest.skipUnless(os.name == "nt", "Windows CreateProcess launch diagnostics")
    def test_process_background_launch_failure_is_typed(self):
        (self.work / "invalid.exe").write_bytes(b"not an executable")
        for method in ("start","iniciar"):
            with self.subTest(method=method):
                result=self.execute('import #process\nprocess.'+method+'("invalid.exe",[])',error="ProcessLaunchError")
                self.assertIn("JL013",result.stderr)

    def test_cli_large_integer_default_stays_exact(self):
        self.lines('''import #cli
va app=cli.create("audit")
va cmd=app.command({name:"go"})
cmd.option("n",{type:"int",defaultValue:9007199254740991})
cmd.action(func(ctx){mostrar(ctx.options.n)})
app.run(["go"])
''',["9007199254740991"])

    def test_process_direct_arguments_capture_and_exit_code(self):
        args=["", "ação 😀", "x & echo SHOULD_NOT_RUN", 'quote"test', "ends\\"]
        code='import json,sys; print(json.dumps(sys.argv[1:],ensure_ascii=False));sys.stderr.write("ERRO");sys.exit(7)'
        result=self.execute(f'import #process\nva r=process.run({literal(sys.executable)},{literal(["-c",code,*args])})\nmostrar(r.output);mostrar(r.error);mostrar(r.code)')
        lines=result.stdout.splitlines()
        self.assertEqual(json.loads(lines[0]),args)
        self.assertIn("ERRO",lines)
        self.assertEqual(lines[-1],"7")

    def test_process_timeout_and_output_limit(self):
        result=self.execute(f'import #process\nva r=process.executar({literal(sys.executable)},["-c","import time; time.sleep(3)"],{{timeout:80 ms}})\nmostrar(r.timedOut);mostrar(r.code)')
        self.assertEqual(result.stdout.splitlines(),["true","124"])
        result=self.execute(f'import #process\nva r=process.run({literal(sys.executable)},["-c","import sys;sys.stdout.write(\'a\'*1200000);sys.stderr.write(\'b\'*1200000)"])\nmostrar(r.output.length());mostrar(r.error.length());mostrar(r.outputTruncated)')
        self.assertEqual(result.stdout.splitlines(),["1048576","1048576","true"])

    def test_process_missing_program_pid_and_nul_validation(self):
        self.execute('import #process\nprocess.run("jls-nonexistent-program-34",[])',error="JL")
        for pid in ("0","-1","1.5","4294967296",'"1e100".toFloat()','"1e308".toFloat()*"1e308".toFloat()'):
            self.execute('import #process\nprocess.exists('+pid+')',error="JL013")
        self.execute(f'import #process\nprocess.start({literal(sys.executable)},["-c","pass","bad\\0argument"])',error="JL013")

    def test_process_handle_wait_timeout_cancel_and_finished(self):
        self.lines(f'''import #process
va p=process.start({literal(sys.executable)},["-c","import time;time.sleep(3)"])
try{{p.wait(20 ms)}}catch(e){{mostrar(e.code);mostrar(e.message.contem("ProcessTimeoutError"))}}
p.terminate()
mostrar(p.active())
mostrar(p.wait())
p.terminate()
''',["JL013","true","false","1"] if os.name=="nt" else ["JL013","true","false","143"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
