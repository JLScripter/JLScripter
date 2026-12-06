import pathlib, tempfile, subprocess, sys, shlex
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from native_response import shorten_link, argv_windows, patch_plan, WRAPPER

def check():
    with tempfile.TemporaryDirectory(prefix='jls rsp ') as d:
        b=pathlib.Path(d); rule='CXX_EXECUTABLE_LINKER__jls_Release'
        args=['CMakeFiles/jls.dir/src/very_long_component_%04d.cpp.obj'%i for i in range(259)]
        tail=' '.join(args)+' -o jls.exe -Wl,--out-implib,libjls.dll.a "D:/a b/libsqlite.a" -lkernel32'
        original='C:\\Windows\\System32\\cmd.exe /C "cd . && C:\\msys64\\ucrt64\\bin\\c++.exe '+tail+' && cd ."'
        assert WRAPPER.fullmatch(original)
        shortened=shorten_link(original,rule,b)
        assert len(shortened)<7000 and shortened.startswith('C:\\Windows') and shortened.endswith(' && cd ."')
        rsp=next((b/'.jls-native').glob('*.rsp')); assert len(rsp.read_text().splitlines())==len(argv_windows(tail)); assert '"D:/a b/libsqlite.a"' in rsp.read_text()
        assert argv_windows(r'"D:\a b\x.obj" -DNAME=\"a\"')==[r'D:\a b\x.obj','-DNAME="a"']
        plan=b/'jls-native-build.plan'; enc=lambda x:x.encode().hex(); plan.write_text('JLS_NATIVE_BUILD_V2\nBUILD '+enc(str(b))+'\nTASK '+enc(rule)+' '+enc(original)+' '+enc('yes')+'\nOUT '+enc('jls.exe')+'\nEND\n'); ts=plan.stat().st_mtime_ns
        assert patch_plan(plan)==1 and plan.stat().st_mtime_ns==ts and patch_plan(plan)==0
        assert (b/'jls-native-build.plan.before-rsp').exists()
        # Actual GCC compile and link, with a long list of object paths containing spaces.
        (b/'main.cpp').write_text('int main(){return 0;}'); (b/'empty.cpp').write_text('// empty\n')
        subprocess.run(['g++','-c','main.cpp','-o','main.o'],cwd=b,check=True); subprocess.run(['g++','-c','empty.cpp','-o','empty.o'],cwd=b,check=True)
        objects=[]
        for i in range(260):
            name='long path to an object file %04d.o'%i; (b/name).write_bytes((b/'empty.o').read_bytes()); objects.append('"'+name+'"')
        command='g++ main.o '+' '.join(objects)+' -o "result exe"'; assert len(command)>8191
        short=shorten_link(command,rule,b); subprocess.run(shlex.split(short),cwd=b,check=True); subprocess.run([str(b/'result exe')],check=True)
        print('PASS: Windows wrapper, argument preservation, plan backup/idempotence, real GCC link')
if __name__=='__main__':check()
