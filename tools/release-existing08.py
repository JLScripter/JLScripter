"""Package or install the already-built executable; no CMake or native compile."""
import argparse, os, pathlib, sys
from native_release_actions import (execute, exe_for, installer_receipt, require, sha, run)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--install-only',action='store_true',help='Reuse a verified installer receipt; do not regenerate it')
    p.add_argument('--install',action='store_true',help='Open official installer interactively after packaging')
    p.add_argument('--site',action='store_true',help='Build local site after packaging')
    a=p.parse_args();root=pathlib.Path(__file__).resolve().parent.parent;build=root/'build'
    require(not(a.install_only and (a.install or a.site)), '--install-only nao combina com outras opcoes')
    if a.install or a.install_only:execute(root,build,'install-app',True)
    require(exe_for(build).is_file(),'build/jls.exe ausente; compile primeiro')
    state=build/'.jls-native';state.mkdir(exist_ok=True);lock=state/'lock'
    try:lock.mkdir()
    except FileExistsError:raise ValueError('Build em andamento ou lock anterior: '+str(lock))
    try:
        print('[RELEASE] Binario existente; fontes nao verificadas nem recompiladas.',flush=True)
        if a.install_only:
            installer_receipt(root,build);execute(root,build,'install-app');return
        exe=exe_for(build);before=sha(exe)
        run([str(exe),'version'],root,os.environ.copy());run([str(exe),'-r','build','--help'],root,os.environ.copy())
        # Respect custom release hooks rather than silently bypassing them.
        hooks=root/'jls-native-actions.txt'
        if hooks.is_file():
            names={line.split('|',1)[0].strip() for line in hooks.read_text(encoding='utf-8-sig').splitlines() if line.strip() and not line.lstrip().startswith('#')}
            require(not names.intersection({'test','installer',*(['site'] if a.site else [])}),'hooks personalizados encontrados; use jls run update --use-built apos compilar Build 08')
        execute(root,build,'installer',True)
        if a.site:execute(root,build,'site',True)
        execute(root,build,'test');require(sha(exe)==before,'runtime alterado durante testes')
        execute(root,build,'installer')
        if a.site:execute(root,build,'site')
        if a.install:execute(root,build,'install-app')
        print('[OK] Distribuicao concluida sem recompilar.',flush=True)
    finally:lock.rmdir()
if __name__=='__main__':
    try:main()
    except (OSError,ValueError,KeyError,TypeError) as e:sys.exit('[RELEASE ERROR] '+str(e))
