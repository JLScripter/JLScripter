"""Local site and installer builds. No deployment, dependency installation or CMake.
Explicit existing jls-native-actions.txt hooks retain precedence in C++.
"""
import argparse, hashlib, json, os, pathlib, shutil, subprocess, sys, tempfile
P=pathlib.Path

def require(ok,msg):
    if not ok: raise ValueError(msg)
def within(root,p):
    p=(root/p).resolve(); require(p==root or root in p.parents,'caminho fora do checkout: '+str(p));return p

def exe_for(build): return build/('jls.exe' if os.name=='nt' else 'jls')
def config(root):
    p=root/'jls-native-release.json'
    return json.loads(p.read_text(encoding='utf-8-sig')) if p.exists() else {}
def npm_manifest(p):
    f=p/'package.json'
    if not f.is_file():return False
    data=json.loads(f.read_text(encoding='utf-8-sig'));return bool(data.get('scripts',{}).get('build'))
def tool(name):
    p=shutil.which(name);require(p,'ferramenta ausente no PATH: '+name);return p

def resolve(root,build,action):
    cfg=config(root); spec=cfg.get(action,{})
    if action=='test':return root,[str(exe_for(build)),'test'],[],spec
    if action=='site' or action=='extension':
        if 'directory' in spec: d=within(root,spec['directory'])
        elif action=='extension':d=root/'vscode-extension'
        else:
            cand=[p for p in [root,*(root/x for x in ('site','website','web','docs','portal','public'))] if npm_manifest(p)]
            require(len(cand)==1,'site nao identificado de forma unica; defina site.directory em jls-native-release.json: '+str(cand));d=cand[0]
        require(npm_manifest(d),'package.json sem scripts.build: '+str(d))
        npm=tool('npm.cmd' if os.name=='nt' else 'npm')
        argv=[npm,'run','build'];outputs=[within(root,x) for x in spec.get('outputs',[])]
        return d,argv,outputs,spec
    if action=='installer':
        if 'iss' in spec:iss=within(root,spec['iss'])
        else:
            main=root/'installer'/'installer.iss'
            if main.is_file():iss=main
            else:
                cand=sorted(p for p in (root/'installer').rglob('*.iss') if not p.name.lower().startswith('generated-') and not any(x.lower() in ('build','dist','node_modules','.git','output') for x in p.relative_to(root/'installer').parts[:-1]));require(len(cand)==1,'arquivo .iss nao identificado de forma unica; defina installer.iss ou configure hook installer: '+str(cand));iss=cand[0]
        require(iss.is_file() and iss.suffix.lower()=='.iss','arquivo .iss invalido: '+str(iss))
        iscc=spec.get('iscc') or shutil.which('ISCC.exe' if os.name=='nt' else 'iscc')
        if not iscc and os.name=='nt':
            for base in [os.environ.get('ProgramFiles(x86)',''),os.environ.get('ProgramFiles',''),os.environ.get('LOCALAPPDATA','')]:
                if not base:continue
                for rel in ('Inno Setup 7/ISCC.exe','Programs/Inno Setup 7/ISCC.exe','Inno Setup 6/ISCC.exe','Programs/Inno Setup 6/ISCC.exe'):
                    p=P(base)/rel
                    if p.is_file():iscc=str(p);break
                if iscc:break
        require(iscc and (P(iscc).is_file() or shutil.which(iscc)),'ISCC ausente; instale Inno Setup ou defina installer.iscc')
        iscc=str(P(iscc).resolve()) if P(iscc).is_file() else tool(iscc)
        out=build/'native-release'/'installer';return iss.parent,[iscc,'/O'+str(out),str(iss)],[],spec
    raise ValueError('acao sem descoberta automatica: '+action)

def run(argv,cwd,env):
    print('[RUN] '+subprocess.list2cmdline(argv),flush=True)
    if os.name=='nt' and P(argv[0]).suffix.lower() in ('.cmd','.bat'):
        # npm.cmd is a batch entrypoint, use the Windows shell only for this known tool.
        require(not any(c in ''.join(argv) for c in '%!^&|<>\r\n'),'argumento de shell invalido')
        # Windows cmd requires an outer pair of quotes around quoted executable paths.
        shell=os.environ.get('COMSPEC','cmd.exe')
        cmd='"'+shell+'" /d /s /c ""'+argv[0]+'" run build"'
        p=subprocess.run(cmd,executable=shell,cwd=cwd,env=env)
    else:p=subprocess.run(argv,cwd=cwd,env=env)
    require(p.returncode==0,'processo falhou: '+str(p.returncode))

class Files:
    def __init__(self,root):self.root=root;self.tmp=P(tempfile.mkdtemp(prefix='jls-release-'));self.saved=[]
    def copy(self,src,dst):
        src=src.resolve();dst=within(self.root,dst);require(src.is_file(),'artefato ausente: '+str(src));require(src!=dst,'origem igual ao destino')
        require(not dst.exists() or dst.is_file(),'destino nao e arquivo: '+str(dst));require(all(dst!=d for d,_ in self.saved),'destino duplicado: '+str(dst))
        dst.parent.mkdir(parents=True,exist_ok=True);backup=None
        if dst.exists():backup=self.tmp/str(len(self.saved));shutil.copy2(dst,backup)
        self.saved.append((dst,backup));stage=dst.with_name(dst.name+'.jls-stage');require(not stage.exists(),'staging anterior: '+str(stage))
        try:shutil.copy2(src,stage);os.replace(stage,dst)
        finally:
            if stage.exists():stage.unlink()
    def close(self,ok):
        if not ok:
            try:
                for dst,bak in reversed(self.saved):
                    if bak:shutil.copy2(bak,dst)
                    elif dst.exists():dst.unlink()
            except OSError:
                print('[RECOVERY] Backup preservado em '+str(self.tmp),file=sys.stderr);raise
        shutil.rmtree(self.tmp)

def sha(p):
    h=hashlib.sha256()
    with p.open('rb') as f:
        for block in iter(lambda:f.read(1024*1024),b''):h.update(block)
    return h.hexdigest()
def copy_source(root,build,value):
    if value!='@installer':return within(root,value)
    receipt=build/'native-release'/'installer-latest.json'
    require(receipt.is_file(),'gere o instalador antes de copiar @installer')
    data=json.loads(receipt.read_text(encoding='utf-8'));require(data['runtime_sha256']==sha(exe_for(build)),'instalador nao corresponde ao runtime atual')
    files=data['artifacts'];require(len(files)==1,'mais de um instalador; configure origem explicita')
    f=within(root,files[0]['path']);require(f.is_file() and sha(f)==files[0]['sha256'],'instalador ausente ou alterado');return f

def output_stamp(p):
    return (p.stat().st_mtime_ns,p.stat().st_size,sha(p)) if p.is_file() else None

def installer_receipt(root,build):
    receipt=build/'native-release'/'installer-latest.json'
    require(receipt.is_file(),'gere o instalador antes de instalar')
    data=json.loads(receipt.read_text(encoding='utf-8'))
    exe=exe_for(build)
    require(exe.is_file() and data['runtime_sha256']==sha(exe),'instalador nao corresponde ao executavel atual; gere outro instalador')
    artifacts=data['artifacts'];require(len(artifacts)==1,'mais de um instalador; selecione manualmente')
    f=within(root,artifacts[0]['path']);out=(build/'native-release'/'installer').resolve()
    require(out in f.parents and f.suffix.lower()=='.exe','artefato fora da pasta de instaladores')
    require(f.is_file() and f.stat().st_size>0 and sha(f)==artifacts[0]['sha256'],'instalador ausente ou modificado')
    return f,data['runtime_sha256']

def install_app(root,build,check=False):
    require(os.name=='nt','instalacao oficial disponivel apenas no Windows')
    local=os.environ.get('LOCALAPPDATA');require(local,'LOCALAPPDATA ausente')
    installed=P(local)/'Programs'/'JLScript'/'bin'/'jls.exe'
    if check:
        print('[RELEASE] install-app | instalador interativo | '+str(installed),flush=True);return
    f,expected=installer_receipt(root,build)
    print('[INSTALL] Abra o instalador e confirme a atualizacao. Nenhuma instalacao silenciosa.',flush=True)
    run([str(f)],f.parent,os.environ.copy())
    require(installed.is_file() and sha(installed)==expected,'instalador executado, mas o jls.exe oficial nao corresponde ao build; confira o destino e a receita .iss')
    run([str(installed),'version'],root,os.environ.copy())
    run([str(installed),'-r','build','--help'],root,os.environ.copy())
    print('[OK] Aplicativo Windows atualizado e executavel verificado por SHA-256.',flush=True)

def execute(root,build,action,check=False):
    if action=='install-app':return install_app(root,build,check)
    cwd,argv,outputs,spec=resolve(root,build,action)
    copies=spec.get('copies',[])
    for item in copies:
        if item['from']!='@installer':within(root,item['from'])
        within(root,item['to'])
    print('[RELEASE] '+action+' | '+str(cwd)+' | '+subprocess.list2cmdline(argv),flush=True)
    if check:return
    env=os.environ.copy();env.update(JLS_EXECUTABLE=str(exe_for(build)),JLS_BUILD_DIR=str(build),JLS_PROJECT_ROOT=str(root))
    site_candidates=outputs or [cwd/x for x in ("dist/index.html","build/index.html","out/index.html",".next/BUILD_ID")]
    before={f:output_stamp(f) for f in site_candidates} if action=="site" else {}
    files=Files(root);ok=False
    try:
        require(exe_for(build).is_file(),'runtime compilado ausente')
        if action=='installer':
            # Existing Inno recipes commonly consume bin/. Synchronize only local checkout;
            # installed runtime remains untouched. Roll back the copies on failure.
            for f in [exe_for(build),*sorted(build.glob('*.dll'))]:files.copy(f,root/'bin'/f.name)
            out=build/'native-release'/'installer';out.mkdir(parents=True,exist_ok=True)
            # Dedicated fresh output directory: previous artifacts never count as success.
            staging=P(tempfile.mkdtemp(prefix='run-',dir=out));argv[1]='/O'+str(staging)
        for item in copies:files.copy(copy_source(root,build,item['from']),within(root,item['to']))
        run(argv,cwd,env)
        if action=='installer':
            artifacts=sorted(staging.glob('*.exe'));require(artifacts and all(p.stat().st_size>0 for p in artifacts),'ISCC nao gerou instalador .exe')
            for f in artifacts:print('[ARTIFACT] '+str(f),flush=True)
            receipt=build/'native-release'/'installer-latest.json';tmp=receipt.with_suffix('.tmp');tmp.write_text(json.dumps({'runtime_sha256':sha(exe_for(build)),'artifacts':[{'path':str(f.relative_to(root)), 'sha256':sha(f)} for f in artifacts]},indent=2),encoding='utf-8');os.replace(tmp,receipt)
        if action=='site' and not outputs:
            outputs=[x for x in site_candidates if x.is_file()]
            require(outputs,'build do site sem saida conhecida; defina site.outputs')
        for f in outputs:
            require(f.is_file() and f.stat().st_size>0,'saida ausente ou vazia: '+str(f));print('[ARTIFACT] '+str(f),flush=True)
        if action=="site":
            require(spec.get("allowUnchangedOutputs",False) or any(output_stamp(f)!=before.get(f) for f in outputs),"npm terminou sem atualizar as saidas; confira scripts.build ou configure allowUnchangedOutputs para builds incrementais")
            receipt=build/"native-release"/"site-latest.json";receipt.parent.mkdir(parents=True,exist_ok=True)
            tmp=receipt.with_suffix(".tmp");tmp.write_text(json.dumps({"runtime_sha256":sha(exe_for(build)),"artifacts":[{"path":str(f.relative_to(root)),"sha256":sha(f)} for f in outputs]},indent=2),encoding="utf-8");os.replace(tmp,receipt)
        ok=True;print('[OK] '+action+' local concluido.',flush=True)
    finally:files.close(ok)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('action',choices=['test','site','installer','extension','install-app']);p.add_argument('--root',default='.');p.add_argument('--build',default='build');p.add_argument('--check',action='store_true');a=p.parse_args()
    try:
        root=P(a.root).resolve();build=within(root,a.build);execute(root,build,a.action,a.check)
    except (OSError,ValueError,KeyError,TypeError) as e:sys.exit('[RELEASE ERROR] '+str(e))
