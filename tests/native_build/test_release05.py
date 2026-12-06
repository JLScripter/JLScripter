"""Real npm build and installer-command fixture. No Inno Setup execution on Linux."""
import tempfile, subprocess, sys, pathlib, shutil, json, os
P=pathlib.Path;root=P(__file__).resolve().parents[2]
def run(a,d,code=0):
    p=subprocess.run(list(map(str,a)),cwd=d,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT);print(p.stdout,end='');assert p.returncode==code,(a,p.returncode,p.stdout);return p.stdout
with tempfile.TemporaryDirectory() as tmp:
    d=P(tmp); (d/'src').mkdir();(d/'tools').mkdir();(d/'site').mkdir();(d/'installer').mkdir();(d/'bin').mkdir()
    for name in ('native_graph.py','native_response.py','native_archive.py','native_release_actions.py'):shutil.copy(root/'tools'/name,d/'tools')
    runner=d/'runner';run(['g++','-std=c++17','-Wall','-Wextra','-pthread','-I',root/'src',root/'tests/native_build/runner.cpp',root/'src/platform/external_process.cpp','-o',runner],d)
    (d/'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(release LANGUAGES CXX)\nadd_executable(jls src/main.cpp)\n')
    (d/'src/main.cpp').write_text('#include <iostream>\nint main(){std::cout<<"JLScript fixture\\n";return 0;}\n')
    run(['cmake','-S','.','-B','build','-G','Ninja'],d);run(['ninja','-C','build'],d);run([sys.executable,root/'tools/import_native_build.py','--reuse'],d)
    (d/'site/package.json').write_text(json.dumps({'name':'local-site','version':'1.0.0','scripts':{'build':'node build.js'}}))
    (d/'site/build.js').write_text('const fs=require("fs");fs.mkdirSync("dist",{recursive:true});fs.writeFileSync("dist/index.html","<html>JLScript</html>");')
    (d/'installer/setup.iss').write_text('[Setup]\nAppName=Fixture\n')
    iscc=d/'installer/iscc-fixture';iscc.write_text('#!/usr/bin/env python3\nimport pathlib,sys,os\nassert pathlib.Path(os.environ["JLS_PROJECT_ROOT"],"bin/jls").read_bytes()==pathlib.Path(os.environ["JLS_EXECUTABLE"]).read_bytes()\np=pathlib.Path(sys.argv[1][2:]);(p/"setup.exe").write_bytes(b"FIXTURE NOT A REAL INSTALLER")\n');iscc.chmod(0o755)
    (d/'jls-native-release.json').write_text(json.dumps({'installer':{'iscc':str(iscc)},'site':{'copies':[{'from':'@installer','to':'site/public/download/setup.exe'}]}}));(d/'bin/jls').write_text('old')
    run([runner,'update','--site','--installer','--strict'],d);assert (d/'site/dist/index.html').is_file();assert (d/'site/public/download/setup.exe').is_file();assert list((d/'build/native-release/installer').rglob('setup.exe'));assert (d/'bin/jls').read_bytes()==(d/'build/jls').read_bytes()
    (d/'bin/jls').write_text('preserve');iscc.write_text('#!/bin/sh\nexit 9\n');iscc.chmod(0o755);run([runner,'release','--installer','--strict'],d,1);assert (d/'bin/jls').read_text()=='preserve'
    (d/'site/build.js').write_text('console.log("no build");');out=run([runner,'update','--site','--strict'],d,1);assert 'sem atualizar as saidas' in out
    assert (d/'build/native-release/site-latest.json').is_file()
    (d/'site/package.json').unlink();run([runner,'update','--site','--strict'],d,1)
    print('PASS release05: actual npm build; installer command fixture, artifact check, rollback and preflight. Not a real Inno Setup build.')
