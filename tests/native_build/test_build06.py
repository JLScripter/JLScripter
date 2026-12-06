"""Integration test of real C++ profile builds, diagnostics, cache and new directories."""
import tempfile, subprocess, sys, pathlib, shutil, os
P=pathlib.Path;root=P(__file__).resolve().parents[2]
def run(a,d,code=0):
    p=subprocess.run(list(map(str,a)),cwd=d,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT);print(p.stdout,end='');assert p.returncode==code,(a,p.returncode,p.stdout);return p.stdout
with tempfile.TemporaryDirectory() as tmp:
    d=P(tmp);(d/'src/core').mkdir(parents=True);(d/'tools').mkdir()
    for name in ('native_graph.py','native_response.py','native_archive.py'):shutil.copy(root/'tools'/name,d/'tools')
    runner=d/'runner';run(['g++','-std=c++17','-Wall','-Wextra','-pthread','-I',root/'src',root/'tests/native_build/runner.cpp',root/'src/platform/external_process.cpp','-o',runner],d)
    (d/'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(profile LANGUAGES CXX)\nadd_executable(jls src/core/main.cpp src/core/part.cpp)\n')
    (d/'src/core/main.cpp').write_text('#include <iostream>\nint part();int main(){\n#ifdef NDEBUG\nstd::cout<<"release ";\n#else\nstd::cout<<"debug ";\n#endif\nstd::cout<<part()<<"\\n";}\n'); part=d/'src/core/part.cpp';part.write_text('int part(){return 5;}\n')
    run(['cmake','-S','.','-B','build','-G','Ninja','-DCMAKE_BUILD_TYPE=Release'],d);run(['ninja','-C','build'],d);run([sys.executable,root/'tools/import_native_build.py','--reuse'],d)
    def build(*a,code=0):return run([runner,'build','--strict',*a],d,code)
    assert '0 executadas' in build(); assert 'release 5' in run([d/'build/jls'],d)
    assert '0 executadas' in build('--fast-cache');assert '0 executadas' in build('--verify-cache')
    assert '3 executadas' in build('--debug');assert 'debug 5' in run([d/'build/jls'],d);assert '.debug_info' in run(['readelf','-S',d/'build/jls'],d)
    assert '0 executadas' in build('--profile','debug');assert '3 executadas' in build('--development');assert 'debug 5' in run([d/'build/jls'],d)
    assert '3 executadas' in build('--release');assert 'release 5' in run([d/'build/jls'],d)
    sub=d/'src/core/extra';sub.mkdir();new=sub/'new.cpp';new.write_text('int extra(){return 7;}\n');assert '2 executadas' in build();assert 'extra()' in run(['nm','-C',d/'build/jls'],d)
    assert '0 executadas' in build('--fast-cache');new.unlink();assert '1 executadas' in build();assert 'extra()' not in run(['nm','-C',d/'build/jls'],d)
    old=(d/'build/jls').read_bytes();part.write_text('int part(){return no_such_variable;}\n');out=build(code=1);assert '[DIAG] error' in out and 'part.cpp:1:' in out and 'Dica:' in out;assert (d/'build/jls').read_bytes()==old
    part.write_text('int part(){return 6;}\n');assert '2 executadas' in build();assert 'release 6' in run([d/'build/jls'],d)
    print('PASS build06 profiles, persistent cache, nested discovery, diagnostics, preservation and recovery')
