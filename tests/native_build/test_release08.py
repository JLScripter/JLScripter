"""Real native build + reuse distribution; installer fixture, not Windows Inno Setup."""
import pathlib as P, tempfile, subprocess, sys, json, shutil, os
root=P.Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/'tools'))
from native_release_actions import installer_receipt, sha

def run(argv,d,code=0):
    p=subprocess.run(list(map(str,argv)),cwd=d,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT);print(p.stdout,end='');assert p.returncode==code,(argv,p.returncode,p.stdout);return p.stdout
with tempfile.TemporaryDirectory() as tmp:
    d=P.Path(tmp);(d/'src').mkdir();(d/'installer').mkdir();(d/'tools').mkdir()
    for f in ('native_graph.py','native_response.py','native_archive.py','native_release_actions.py','release-existing08.py'):shutil.copy2(root/'tools'/f,d/'tools')
    runner=d/'runner';run(['g++','-std=c++17','-pthread','-I',root/'src',root/'tests/native_build/runner.cpp',root/'src/platform/external_process.cpp','-o',runner],d)
    (d/'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(release LANGUAGES CXX)\nadd_executable(jls src/main.cpp)\n')
    src=d/'src/main.cpp';src.write_text('#include <iostream>\nint main(){std::cout<<"JLScript fixture\\n";return 0;}\n')
    run(['cmake','-S','.','-B','build','-G','Ninja'],d);run(['ninja','-C','build'],d);run([sys.executable,root/'tools/import_native_build.py','--reuse'],d)
    for f in ('installer.iss','generated-version.iss','generated-runtime-files.iss'):(d/'installer'/f).write_text('[Setup]\nAppName=Fixture\n')
    iscc=d/'installer/iscc-fixture';iscc.write_text('#!/usr/bin/env python3\nimport pathlib,sys,os\nassert pathlib.Path(sys.argv[2]).name=="installer.iss"\nassert pathlib.Path(os.environ["JLS_PROJECT_ROOT"],"bin/jls").read_bytes()==pathlib.Path(os.environ["JLS_EXECUTABLE"]).read_bytes()\n(pathlib.Path(sys.argv[1][2:])/"setup.exe").write_bytes(b"fixture only")\n');iscc.chmod(0o755)
    (d/'jls-native-release.json').write_text(json.dumps({'installer':{'iscc':str(iscc)}}))
    exe=d/'build/jls';before=sha(exe);src.write_text('int main(){ deliberate_compile_error; }')
    out=run([runner,'update','--installer','--use-built','--strict'],d);assert 'fontes nao verificadas' in out and 'Native Build ===' not in out and sha(exe)==before
    f,expected=installer_receipt(d,d/'build');assert expected==before
    run([sys.executable,d/'tools/release-existing08.py'],d);assert sha(exe)==before
    f,expected=installer_receipt(d,d/'build');f.write_bytes(b'tampered')
    try:installer_receipt(d,d/'build')
    except ValueError:pass
    else:raise AssertionError('tampered installer accepted')
    lock=d/'build/.jls-native/lock';lock.mkdir();run([sys.executable,d/'tools/release-existing08.py'],d,1);lock.rmdir()
    run([runner,'update','--installer','--strict'],d,1);assert sha(exe)==before
    print('PASS: explicit no-build packaging, primary ISS selection, receipt validation, locking, and normal build failure preservation; actual Windows installation not exercised.')
