from pathlib import Path
import subprocess, tempfile, sys, os, time
ROOT=Path(__file__).resolve().parents[2];sys.path.insert(0,str(ROOT/'tools'))
from native_archive import translate
from upgrade_native_plan import patch
from native_response import shorten_link
# Verify expected Windows wrapper and reject non-equivalent removal.
cmd=r'cmd.exe /C "cd . && C:\msys64\ucrt64\bin\cmake.exe -E rm -f libjls_sqlite.a && C:\msys64\ucrt64\bin\ar.exe qc libjls_sqlite.a CMakeFiles/sqlite.dir/sqlite.c.obj && C:\msys64\ucrt64\bin\ranlib.exe libjls_sqlite.a && cd ."'
rule='C_STATIC_LIBRARY_LINKER__jls_sqlite_Release'
assert translate(cmd,rule,'libjls_sqlite.a',True).startswith('@jls-native archive ')
assert translate(cmd.replace('rm -f','rm -rf'),rule,'libjls_sqlite.a',True)==cmd.replace('rm -f','rm -rf')
assert translate(cmd,rule,'other.a',True)==cmd

def run(a,cwd,rc=0):
    p=subprocess.run([str(x) for x in a],cwd=cwd,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT);print(p.stdout,end='');assert p.returncode==rc,(a,p.returncode,p.stdout);return p.stdout
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp);(d/'src').mkdir();runner=d/'runner'
    run(['g++','-std=c++17','-Wall','-Wextra','-pthread','-I',ROOT/'src',ROOT/'tests/native_build/runner.cpp',ROOT/'src/platform/external_process.cpp','-o',runner],d)
    (d/'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.16)
project(Archive LANGUAGES C CXX)
add_library(jls_sqlite STATIC src/sqlite.c)
add_executable(jls src/main.cpp)
target_link_libraries(jls PRIVATE jls_sqlite)
add_custom_command(TARGET jls PRE_LINK COMMAND ${CMAKE_COMMAND} -E sleep 3 VERBATIM)
'''.replace('add_custom_command(TARGET jls PRE_LINK COMMAND ${CMAKE_COMMAND} -E sleep 3 VERBATIM)',''))
    c=d/'src/sqlite.c';c.write_text('int value(void){return 42;}\n');(d/'src/main.cpp').write_text('extern "C" int value();int main(){return value()!=42;}\n')
    run(['cmake','-S','.','-B','build','-G','Ninja'],d);run(['ninja','-C','build','jls'],d)
    run([sys.executable,ROOT/'tools/import_native_build.py','--reuse'],d)
    plan=d/'jls-native-build.plan';assert 'archive' in bytes.fromhex(next(l.split()[2] for l in plan.read_text().splitlines() if l.startswith('TASK ') and b'STATIC_LIBRARY_LINKER' in bytes.fromhex(l.split()[1]))).decode()
    # Replace archive task with original imported CMake command, then patch existing plan.
    lines=plan.read_text().splitlines();old='';
    for i,l in enumerate(lines):
        if l.startswith('TASK ') and b'STATIC_LIBRARY_LINKER' in bytes.fromhex(l.split()[1]):
            f=l.split();old=': && /usr/bin/cmake -E rm -f libjls_sqlite.a && /usr/bin/ar qc libjls_sqlite.a CMakeFiles/jls_sqlite.dir/src/sqlite.c.o && /usr/bin/ranlib libjls_sqlite.a && :';f[2]=old.encode().hex();lines[i]=' '.join(f)
    plan.write_text('\n'.join(lines)+'\n');stamp=plan.stat().st_mtime_ns;assert patch(plan)==0;assert plan.stat().st_mtime_ns==stamp;assert patch(plan)==0
    def build(*args,rc=0):return run([runner,'build','--strict',*args],d,rc)
    build();c.write_text('int value(void){return 42;} // edit\n');assert '3 executadas' in build();run([d/'build/jls'],d);assert '0 executadas' in build()
    # Make a real task deliberately slow to exercise heartbeat with captured output.
    lines=plan.read_text().splitlines();
    for i,l in enumerate(lines):
        if l.startswith('TASK ') and b'EXECUTABLE_LINKER' in bytes.fromhex(l.split()[1]):
            f=l.split();f[2]=('sleep 3 && '+bytes.fromhex(f[2]).decode()).encode().hex();f[3]=b'no'.hex();lines[i]=' '.join(f)
    plan.write_text('\n'.join(lines)+'\n');out=build();assert 'Ativos: jls' in out and '100%' in out
    # Fail native archive, verify original archive bytes retained.
    old_archive=(d/'build/libjls_sqlite.a').read_bytes();lines=plan.read_text().splitlines()
    for i,l in enumerate(lines):
        if l.startswith('TASK ') and b'STATIC_LIBRARY_LINKER' in bytes.fromhex(l.split()[1]):
            f=l.split();cmd=bytes.fromhex(f[2]).decode().split();cmd[4]='/bin/false'.encode().hex();f[2]=' '.join(cmd).encode().hex();f[3]=b'no'.hex();lines[i]=' '.join(f)
    plan.write_text('\n'.join(lines)+'\n');out=build(rc=1);assert '[FALHA]' in out and (d/'build/libjls_sqlite.a').read_bytes()==old_archive
print('PASS: Windows archive parsing; native static library; strict mode; existing plan upgrade; heartbeat; failed archive preserved.')
