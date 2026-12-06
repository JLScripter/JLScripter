import tempfile, subprocess, sys, pathlib, shutil
P=pathlib.Path; root=P(__file__).resolve().parents[2]
def run(a,d,code=0):
    p=subprocess.run(list(map(str,a)),cwd=d,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT);print(p.stdout,end='');assert p.returncode==code,(a,p.returncode,p.stdout);return p.stdout
with tempfile.TemporaryDirectory() as tmp:
    d=P(tmp); (d/'src').mkdir();(d/'tools').mkdir();shutil.copy(root/'tools/native_graph.py',d/'tools');shutil.copy(root/'tools/native_response.py',d/'tools');shutil.copy(root/'tools/native_archive.py',d/'tools')
    runner=d/'runner';run(['g++','-std=c++17','-Wall','-Wextra','-pthread','-I',root/'src',root/'tests/native_build/runner.cpp',root/'src/platform/external_process.cpp','-o',runner],d)
    (d/'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(graph LANGUAGES CXX)\nadd_executable(jls src/main.cpp src/part.cpp)\n')
    (d/'src/main.cpp').write_text('#include <iostream>\nint part(); int main(){std::cout<<"JLScript "<<part()<<"\\n";return 0;}\n'); (d/'src/part.cpp').write_text('int part(){return 5;}\n')
    run(['cmake','-S','.','-B','build','-G','Ninja'],d);run(['ninja','-C','build'],d);run([sys.executable,root/'tools/import_native_build.py','--reuse'],d)
    def build(*a,code=0):return run([runner,'build','--strict',*a],d,code)
    assert '0 executadas' in build();new=d/'src/new.cpp';new.write_text('int extra(){return 9;}\n');o=build();assert '[GRAPH] Adicionado: src/new.cpp' in o and '2 executadas' in o
    assert '0 executadas' in build();assert 'extra()' in run(['nm','-C',d/'build/jls'],d)
    new.unlink();assert '1 executadas' in build();assert 'extra()' not in run(['nm','-C',d/'build/jls'],d)
    (d/'src/tests').mkdir();(d/'src/tests/main.cpp').write_text('int main(){return 0;}\n');old=(d/'jls-native-build.plan').read_bytes();build(code=1);assert (d/'jls-native-build.plan').read_bytes()==old
    (d/'jls-native-sources.txt').write_text('src/tests/main.cpp|ignore\n');assert '0 executadas' in build();assert '0 executadas' in build()
    print('PASS graph05: add/remove/direct link, no-change cache, ambiguous source rejection, explicit ignore')
