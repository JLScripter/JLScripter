"""Native incremental graph maintenance. No CMake/Ninja subprocesses.
Only direct-linked translation units with compatible, known compile recipes are inferred.
"""
import argparse, hashlib, os, pathlib, re, shlex, subprocess, sys
from native_response import argv_windows, gcc_quote, segments, WRAPPER, DRIVER
from native_archive import encode
P=pathlib.Path

def dec(s): return '' if s=='-' else bytes.fromhex(s).decode('utf-8')
def row(tag,*xs): return ' '.join([tag,*map(encode,xs)])
def parse(raw):
    lines=raw.decode('utf-8').splitlines()
    if not lines or lines[0]!='JLS_NATIVE_BUILD_V2': raise ValueError('plano invalido')
    head=[]; tasks=[]; task=None
    for line in lines[1:]:
        f=line.split(); tag=f[0]; vals=list(map(dec,f[1:]))
        if tag=='TASK':
            if task is not None: raise ValueError('TASK aninhada')
            task=[(tag,vals)]
        elif tag=='END':
            if task is None: raise ValueError('END invalido')
            tasks.append(task); task=None
        elif task is None: head.append((tag,vals))
        else: task.append((tag,vals))
    if task is not None: raise ValueError('TASK incompleta')
    return head,tasks

def get(t,tag): return [v[0] for k,v in t if k==tag]
def norm(base,x): return os.path.normcase(os.path.abspath(base/x.replace('\\',os.sep)))
def recipe(t): return t[0][1][:2]
def fmt_arg(x):
    if any(c in x for c in ('\r','\n','\0')): raise ValueError('argumento invalido')
    if os.name=='nt':
        if any(c in x for c in '%!^&|<>'): raise ValueError('metacaractere Windows nao suportado')
        return subprocess.list2cmdline([x])
    return shlex.quote(x)
def tokens(s): return argv_windows(s) if os.name=='nt' else shlex.split(s)
def simple(cmd):
    if any(c in cmd for c in ('\n','\r','&&','||',';','|','<','>','`','%','!','^')): raise ValueError('receita de compilacao nao simples')
    a=tokens(cmd)
    if not a or not DRIVER.search(a[0]): raise ValueError('driver nao reconhecido')
    return a

def link_parts(cmd,build):
    wrap=WRAPPER.fullmatch(cmd.strip()) if os.name=='nt' else None
    body=wrap.group(2) if wrap else cmd
    parts=segments(body); found=[]
    for i in range(0,len(parts),2):
        a=tokens(parts[i].strip())
        if a and DRIVER.search(a[0]): found.append((i,a))
    if len(found)!=1: raise ValueError('linker ambiguo')
    i,a=found[0]; rsp=[x for x in a[1:] if x.startswith('@')]
    if rsp:
        if len(rsp)!=1 or len(a)!=2: raise ValueError('response file misto nao suportado')
        args=shlex.split((build/rsp[0][1:]).read_text(encoding='utf-8'),posix=True)
    else: args=a[1:]
    if any(x.startswith('@') for x in args): raise ValueError('response file aninhado')
    return wrap,parts,i,a[0],args

def link_command(parts,build,args):
    wrap,pieces,i,exe,_=parts
    data=('\n'.join(map(gcc_quote,args))+'\n').encode()
    folder=build/'.jls-native'; folder.mkdir(parents=True,exist_ok=True)
    rsp=folder/('link-'+hashlib.sha256(data).hexdigest()[:24]+'.rsp')
    if not rsp.exists(): rsp.write_bytes(data)
    pieces[i]=' '+fmt_arg(exe)+' '+fmt_arg('@'+rsp.as_posix())+' '
    result=''.join(pieces).strip()
    return wrap.group(1)+'"'+result+'"' if wrap else result

def refresh(path):
    path=P(path).resolve(); st=path.stat(); raw=path.read_bytes(); head,tasks=parse(raw)
    root=P(get(head,'ROOT')[0]); build=P(get(head,'BUILD')[0]); target=get(head,'TARGET')[0]
    if root!=path.parent or target not in ('jls','jls.exe'): raise ValueError('somente plano jls deste checkout')
    for c in get(head,'CONFIG'):
        p=root/c
        if not p.is_file() or p.stat().st_mtime_ns>st.st_mtime_ns: raise ValueError('configuracao alterada; migracao explicita necessaria: '+c)
    old=set(get(head,'SOURCE')); now={p.relative_to(root).as_posix() for p in (root/'src').rglob('*') if p.is_file() and p.suffix.lower() in ('.c','.cc','.cpp','.cxx','.rc')}
    added=sorted(now-old); removed=sorted(old-now)
    if not added and not removed: print('[GRAPH] Inventario atualizado.'); return
    # Only one executable linker; reject unrelated targets rather than guessing.
    links=[t for t in tasks if 'EXECUTABLE_LINKER' in recipe(t)[0].upper() and any(P(x).name in ('jls','jls.exe') for x in get(t,'OUT'))]
    if len(links)!=1: raise ValueError('linker de jls nao identificado')
    link=links[0]; lp=link_parts(recipe(link)[1],build); args=lp[-1]; linkin=get(link,'IN'); linkkeys={norm(build,x) for x in linkin}; argkeys={norm(build,x) for x in args if not x.startswith('-')}
    srcmap={}; direct={}
    for t in tasks:
        rule,cmd=recipe(t)
        if 'COMPILER' not in rule.upper(): continue
        sources=[x for x in get(t,'IN') if P(x).suffix.lower() in ('.c','.cc','.cpp','.cxx','.rc')]
        if len(sources)!=1: continue
        try: rel=P(norm(build,sources[0])).relative_to(P(norm(root,'src'))).as_posix(); rel='src/'+rel
        except ValueError: continue
        srcmap.setdefault(rel,[]).append(t)
        outs=get(t,'OUT')
        if len(outs)==1 and norm(build,outs[0]) in linkkeys & argkeys: direct.setdefault(rel,[]).append(t)
    # Optional explicit template mappings for a different folder: new file|existing source.
    mappings={}; ignores=set(); policy=root/'jls-native-sources.txt'
    if policy.exists():
        for line in policy.read_text(encoding='utf-8-sig').splitlines():
            if not line.strip() or line.lstrip().startswith('#'): continue
            a,b=map(str.strip,line.split('|',1))
            if a in mappings or a in ignores: raise ValueError('regra duplicada: '+a)
            if b=='ignore': ignores.add(a)
            else: mappings[a]=b
    def template(src,t,new):
        rule,cmd=recipe(t); oldin=[x for x in get(t,'IN') if norm(build,x)==norm(root,src)]
        out=get(t,'OUT')[0]; dep=get(t,'DEPFILE')
        if len(oldin)!=1 or len(dep)!=1 or not out.replace('\\','/').endswith(src+('.obj' if out.endswith('.obj') else '.o')): raise ValueError('receita sem padrao de objeto/depfile: '+src)
        # Replace exact file operands, including CMake's Windows depfile separator form.
        newout=out.replace('\\','/').replace(src,new); newdep=dep[0].replace('\\','/').replace(src,new)
        if newout==out or newdep==dep[0]: raise ValueError('nome de saida nao derivavel')
        newin=(root/new).as_posix(); repl={norm(build,oldin[0]):newin,norm(build,out):newout,norm(build,dep[0]):newdep}
        a=simple(cmd); counts={k:0 for k in repl}
        for i,x in enumerate(a):
            k=norm(build,x)
            if k in repl: a[i]=repl[k]; counts[k]+=1
        if not all(counts.values()) or '-c' not in a or '-o' not in a: raise ValueError('argumentos de compilacao nao reconhecidos: '+src)
        if any(k in ('VIRTUAL',) for k,v in t): raise ValueError('objeto virtual nao suportado')
        newt=[('TASK',[rule,' '.join(map(fmt_arg,a)),'no']),('OUT',[newout]),('DEPFILE',[newdep])]
        newt += [('IN',[newin if norm(build,x)==norm(root,src) else x]) for x in get(t,'IN')]
        newt += [('ORDER',[x]) for x in get(t,'ORDER')]
        return newt,newout
    newtasks=[]; newouts=[]; drop=[]
    for new in added:
        if new in ignores: print('[GRAPH] Ignorado por regra:',new); continue
        candidates=[mappings[new]] if new in mappings else [s for s in direct if P(s).parent==P(new).parent and P(s).suffix.lower()==P(new).suffix.lower() and s not in removed]
        if not candidates and new not in mappings:
            for parent in P(new).parents:
                if parent==P('src') or parent==P('.'):break
                candidates=[s for s in direct if parent in P(s).parents and P(s).suffix.lower()==P(new).suffix.lower() and s not in removed]
                if candidates:break
        if new not in mappings and (P(new).stem.lower() in ('main','test','tests') or 'test' in P(new).stem.lower() or any(x.lower() in ('test','tests','examples','benchmarks') for x in P(new).parts)): candidates=[]
        choices=[]
        for src in sorted(candidates):
            if P(src).suffix.lower()!=P(new).suffix.lower(): raise ValueError('linguagem do template difere: '+new)
            if len(direct.get(src,[]))!=1 or len(srcmap.get(src,[]))!=1: continue
            choices.append(template(src,direct[src][0],new))
        if not choices or any(x!=choices[0] for x in choices[1:]): raise ValueError('sem template unico para '+new+'; configure jls-native-sources.txt (arquivo|template ou ignore)')
        t,out=choices[0]; newtasks.append(t);newouts.append(out);print('[GRAPH] Adicionado:',new)
    for src in removed:
        if src in ignores or src not in srcmap: print('[GRAPH] Removido do inventario:',src); continue
        if len(direct.get(src,[]))!=1 or len(srcmap[src])!=1: raise ValueError('remocao ambigua: '+src)
        t=direct[src][0];out=get(t,'OUT')[0]; k=norm(build,out)
        if any(norm(build,x)==k for other in tasks if other is not link and other is not t for tag in ('IN','ORDER','DEP') for x in get(other,tag)): raise ValueError('objeto usado por outra tarefa: '+src)
        drop.append((t,k));print('[GRAPH] Removido do linker:',src)
    dropkeys={k for _,k in drop}; args=[x for x in args if norm(build,x) not in dropkeys]
    if newouts:
        positions=[i for i,x in enumerate(args) if norm(build,x) in (linkkeys & argkeys) and x.lower().endswith(('.o','.obj'))]
        if not positions: raise ValueError('posicao de objetos no linker ausente')
        args[positions[-1]+1:positions[-1]+1]=newouts
    if drop or newouts:
        newcmd=link_command(lp,build,args); link[:]=[('TASK',[recipe(link)[0],newcmd,'no'])]+[(k,v) for k,v in link[1:] if not(k=='IN' and norm(build,v[0]) in dropkeys)]+[('IN',[x]) for x in newouts]
    tasks=[t for t in tasks if not any(t is oldt for oldt,_ in drop)]; idx=next(i for i,t in enumerate(tasks) if t is link);tasks[idx:idx]=newtasks
    head=[(k,v) for k,v in head if k!='SOURCE']+[('SOURCE',[x]) for x in sorted(now)]
    data='\n'.join(['JLS_NATIVE_BUILD_V2']+[row(k,*v) for k,v in head]+[line for t in tasks for line in [*[row(k,*v) for k,v in t],'END']])+'\n'
    backup=path.with_name(path.name+'.before-graph05');
    if not backup.exists(): backup.write_bytes(raw)
    tmp=path.with_name(path.name+'.graph05-tmp');tmp.write_text(data,encoding='utf-8');os.utime(tmp,ns=(st.st_atime_ns,st.st_mtime_ns));tmp.replace(path)
    print(f'[GRAPH] {len(added)} novos, {len(removed)} removidos; {len(tasks)} tarefas. Cache preservado.')

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--plan',default='jls-native-build.plan');p.add_argument('--locked',action='store_true');a=p.parse_args()
    try:
        head,_=parse(P(a.plan).read_bytes());lock=P(get(head,'BUILD')[0])/'.jls-native'/'lock'
        if not a.locked:
            lock.parent.mkdir(parents=True,exist_ok=True);lock.mkdir()
        try: refresh(a.plan)
        finally:
            if not a.locked:lock.rmdir()
    except (OSError,ValueError,IndexError) as e:sys.exit('[GRAPH ERROR] '+str(e))
