"""Test orchestration with actual runtime JSON/SHA256, fixture backend (not real DISC/WASM)."""
import json, os, pathlib, subprocess, tempfile, sys
runner=pathlib.Path(sys.argv[1]).resolve()
def run(root,*args,ok=True):
    p=subprocess.run([str(runner),'run','build',*args],cwd=root,text=True,capture_output=True)
    print(p.stdout+p.stderr,end='');assert (p.returncode==0)==ok,p.returncode;return p.stdout+p.stderr
with tempfile.TemporaryDirectory() as tmp:
    root=pathlib.Path(tmp); a=root/'alpha'; a.mkdir(); b=root/'beta'; b.mkdir()
    assert 'Nenhum projeto' in run(root)
    (a/'app.jls').write_text('mostrar("a")')
    (a/'package.json').write_text(json.dumps({'name':'alpha','version':'2.1.0','jlscript':{'entry':'app.jls','app':{'name':'Alpha App','id':'com.example.alpha'},'build':{'target':'dist'}}}))
    assert 'DISPATCH dist' in run(a)
    assert json.loads((a/'dist/jls-app.json').read_text())['name']=='Alpha App'
    assert 'DISPATCH' not in run(a)
    file=a/'app.jls'; st=file.stat();file.write_text('mostrar("b")');os.utime(file,ns=(st.st_atime_ns,st.st_mtime_ns));assert 'DISPATCH dist' in run(a)
    old=(a/'dist/example.wasm').read_bytes();(a/'fail.flag').write_text('fail');run(a,ok=False);assert (a/'dist/example.wasm').read_bytes()==old
    (a/'fail.flag').unlink();(a/'dist/example.wasm').unlink();assert 'DISPATCH dist' in run(a)
    (a/'src').mkdir();(a/'src/helper.jls').write_text('va x = 1');assert 'DISPATCH dist' in run(root,'--project',str(a/'src'))
    (b/'app.jls').write_text('mostrar("b")');assert 'DISPATCH disc' in run(root,'--project',str(a),'--project',str(b))
    assert '[CACHE]' in run(root,'--all')
    assert 'DISPATCH disc' in run(b,'auto','disc','--once','--force')
    (b/'package.json').write_text(json.dumps({'jlscript':{'security':{'shell':False}}}));run(b,ok=False)
    (b/'package.json').write_text(json.dumps({'jlscript':{'entry':'../alpha/app.jls'}}));run(b,ok=False)
    (b/'package.json').unlink();(b/'app.jls').write_text('   ');run(b,ok=False)
    print('PASS: universal orchestration (fixture backend)')
# Foreground watcher and change batching (POSIX signal test).
if os.name!='nt':
    import time, signal
    with tempfile.TemporaryDirectory() as tmp:
        root=pathlib.Path(tmp); src=root/'app.jls';src.write_text('mostrar(1)')
        log=root.parent/(root.name+'-watch.log')
        with log.open('w') as f:
            proc=subprocess.Popen([str(runner),'run','build','auto','dist'],cwd=root,stdout=f,stderr=subprocess.STDOUT)
            try:
                deadline=time.monotonic()+10
                while not (root/'dist/example.wasm').exists() and time.monotonic()<deadline:time.sleep(.1)
                assert (root/'dist/example.wasm').exists()
                before=(root/'dist/example.wasm').stat().st_mtime_ns;src.write_text('mostrar(2)')
                deadline=time.monotonic()+10
                while time.monotonic()<deadline:
                    p=root/'dist/example.wasm'
                    if p.exists() and p.stat().st_mtime_ns!=before:break
                    time.sleep(.1)
                else:raise AssertionError('watch did not rebuild')
            finally:
                proc.send_signal(signal.SIGINT);proc.wait(timeout=10)
        assert proc.returncode==0;print(log.read_text(),end='');log.unlink();print('PASS foreground watcher')
