#!/usr/bin/env python3
"""Import a configured CMake/Ninja graph once; normal execution is native JLS."""
import argparse, json, pathlib, re, subprocess, sys, shutil, shlex, os

from native_response import shorten_link
from native_archive import translate

def run(build, ninja, *args):
    return subprocess.check_output([ninja, *args], cwd=build, text=True, encoding='utf-8', errors='strict')

def words(line):
    # Ninja path escaping, not shell escaping. CMake generated build paths are literal.
    out=[]; cur=''; i=0
    while i<len(line):
        c=line[i]; i+=1
        if c=='$':
            if i==len(line) or line[i] not in '$ :|': raise ValueError('variable in build path: '+line)
            cur+=line[i]; i+=1
        elif c.isspace() or c in ':|':
            if cur: out.append(cur); cur=''
            if c in ':|':
                if c=='|' and i<len(line) and line[i]=='|': c='||'; i+=1
                elif c=='|' and i<len(line) and line[i]=='@': c='|@'; i+=1
                out.append(c)
        else: cur+=c
    if cur: out.append(cur)
    return out

def graph(build):
    edges=[]; seen=set(); variables={}
    def read(path):
        path=path.resolve()
        if path in seen: return
        seen.add(path)
        data=re.sub(r'\$\r?\n[ \t]*','',path.read_text(encoding='utf-8'))
        for line in data.splitlines():
            match=re.fullmatch(r'([A-Za-z_][A-Za-z0-9_]*) = (.*)',line)
            if match:variables[match.group(1)]=match.group(2)
            if line.startswith(('include ','subninja ')):
                p=words(line.split(' ',1)[1]);
                if len(p)!=1: raise ValueError('unsupported include: '+line)
                read(build/p[0]); continue
            if not line.startswith('build '): continue
            expr=line[6:]
            for name in ('cmake_ninja_workdir',):
                if name in variables:expr=expr.replace('${'+name+'}',variables[name]).replace('$'+name,variables[name])
            t=words(expr); k=t.index(':'); outs=[x for x in t[:k] if x!='|']; rule=t[k+1]; deps=[]; order=[]; dest=deps
            for x in t[k+2:]:
                if x=='|': continue
                if x=='||': dest=order; continue
                if x=='|@': raise ValueError('validation edges unsupported: '+line)
                dest.append(x)
            edges.append((outs,rule,deps,order))
    read(build/'build.ninja'); return edges,seen

def native_utility(command):
    """Replace a small, explicit subset of CMake -E with filesystem operations in JLS."""
    text=command.strip(); win=os.name=='nt'
    if win:
        wrapper=re.fullmatch(r'(?i)(?:cmd(?:\.exe)?|"[^"]*cmd\.exe")\s+/C\s+"(.*)"',text)
        if wrapper:text=wrapper.group(1)
    parts=text.split('&&'); cwd='.'
    def tokenize(t):
        return [x[1:-1] if win and len(x)>=2 and x[0]==x[-1]=='"' else x for x in shlex.split(t.strip(),posix=not win)]
    try:
        if len(parts)==2:
            cd=tokenize(parts[0]);
            if cd and cd[0].lower()=='cd' and len(cd)==2:cwd=cd[1]
            elif win and len(cd)==3 and cd[0].lower()=='cd' and cd[1].lower()=='/d':cwd=cd[2]
            else:return command
        elif len(parts)!=1:return command
        tokens=tokenize(parts[-1]);
    except ValueError:return command
    if len(tokens)<4 or pathlib.PurePath(tokens[0].replace('\\','/')).name.lower() not in ('cmake','cmake.exe') or tokens[1]!='-E':return command
    op=tokens[2]; args=tokens[3:]
    if op not in ('copy','copy_if_different','make_directory') or (op.startswith('copy') and len(args)!=2):return command
    if any(any(c in x for c in '|<>;`%') or '$' in x for x in [cwd,*args]):return command
    return '@jls-native '+op+' '+' '.join(x.encode('utf-8').hex() for x in [cwd,*args])

def main():
    p=argparse.ArgumentParser(); p.add_argument('--build',default='build'); p.add_argument('--target',default='jls'); p.add_argument('--ninja',default='ninja'); p.add_argument('--reuse',action='store_true'); a=p.parse_args()
    root=pathlib.Path.cwd().resolve(); b=(root/a.build).resolve(); ninja=shutil.which(a.ninja) or a.ninja
    # A dry run cannot evaluate restat on CMake CONFIGURE_DEPENDS glob checks.
    # Resolve those checks with a real, bounded bootstrap build before reading the graph.
    dry=run(b,ninja,'-n',a.target)
    if 're-running cmake' in dry.lower() or 're-run cmake' in dry.lower():
        print('Verifying configured graph with Ninja (bootstrap only)...',flush=True)
        dry=run(b,ninja,'-j2',a.target)
        print(dry,end='')
        if 'no work to do' not in dry.lower():
            dry=run(b,ninja,'-j2',a.target)
            print(dry,end='')
    reuse=a.reuse and 'no work to do' in dry.lower()
    edges, manifests=graph(b); producers={x:i for i,e in enumerate(edges) for x in e[0]}; selected=[]; visited=set(); visiting=set()
    def visit(i):
        if i in visited:return
        if i in visiting:raise ValueError('cycle in graph')
        visiting.add(i)
        for d in edges[i][2]+edges[i][3]:
            if d in producers:visit(producers[d])
        visiting.remove(i); visited.add(i); selected.append(i)
    if a.target not in producers:raise ValueError('target not found: '+a.target)
    visit(producers[a.target]); commands={x['output']:x['command'] for x in json.loads(run(b,ninja,'-t','compdb','-x'))}
    # Import GCC dependencies recorded by Ninja. Preserve them even though Ninja removes .d files.
    dependencies={}; current=None
    for line in run(b,ninja,'-t','deps').splitlines():
        if not line.strip():current=None;continue
        if not line.startswith(' '):
            current=line.split(': #deps',1)[0] if ': #deps' in line else None
        elif current:dependencies.setdefault(current,[]).append(line.strip())
    def enc(x):return str(x).encode('utf-8').hex() or '-'
    def row(tag,*fields):return ' '.join([tag,*map(enc,fields)])
    # Reuse only after Ninja confirms that the exact configured target is up to date.
    if a.reuse:print('Existing objects verified:',reuse)
    lines=['JLS_NATIVE_BUILD_V2',row('ROOT',root),row('BUILD',b),row('TARGET',a.target)]
    # A topology change must not silently omit a new translation unit. Include source inventory.
    for f in sorted((root/'src').rglob('*')):
        if f.is_file() and f.suffix.lower() in ('.c','.cc','.cpp','.cxx','.rc'):lines.append(row('SOURCE',f.relative_to(root).as_posix()))
    for f in sorted(manifests|{root/'CMakeLists.txt'}):
        if f.exists():lines.append(row('CONFIG',f))
    # CMake regeneration dependencies (CMakeLists, included scripts, version inputs).
    for outs,rule,deps,order in edges:
        if rule=='RERUN_CMAKE':
            for d in deps:
                f=(b/d).resolve()
                if f.is_file() and f not in manifests and (f==root or root in f.parents):lines.append(row('CONFIG',f))
    cmake=[]
    for i in selected:
        outs,rule,deps,order=edges[i]
        cmd=commands.get(outs[0]);
        if rule=='phony':cmd=''
        elif not cmd:cmd=run(b,ninja,'-t','commands','-s',outs[0]).strip()
        if rule!='phony' and not cmd:raise ValueError('missing command: '+outs[0])
        if rule in ('RERUN_CMAKE','CLEAN','HELP'):raise ValueError('unsupported rule: '+rule)
        # Conservative header invalidation is handled by native engine; imported dep paths supplement it.
        dynamic=list(dict.fromkeys(d for o in outs for d in dependencies.get(o,[])))
        cmd=native_utility(cmd)
        cmd=translate(cmd,rule,outs[0])
        cmd=shorten_link(cmd,rule,b) if os.name=='nt' else cmd
        if re.search(r'(?i)cmake(?:\.exe)?[" ]+-(?:E|S|B|P|D|\-)',cmd):cmake.append(outs[0])
        lines.append(row('TASK',rule,cmd,'yes' if reuse and rule!='phony' else 'no'))
        mf=re.search(r'(?:^|\s)-MF\s+(?:"([^"]+)"|([^\s]+))',cmd)
        if mf:lines.append(row('DEPFILE',mf.group(1) or mf.group(2)))
        for x in outs:lines.append(row('OUT',x))
        for x in deps:lines.append(row('IN',x))
        for x in order:lines.append(row('ORDER',x))
        for x in dynamic:lines.append(row('DEP',x))
        # CMake custom targets can have a symbolic output, not an actual file.
        if rule=='CUSTOM_COMMAND':
            for x in outs:
                if re.fullmatch(r'CMakeFiles/[^/]+',x.replace('\\','/')) and not (b/x).exists():lines.append(row('VIRTUAL',x))
        lines.append('END')
    path=root/'jls-native-build.plan'; tmp=path.with_suffix('.tmp');tmp.write_text('\n'.join(lines)+'\n',encoding='utf-8');tmp.replace(path)
    print('Imported',len(selected),'tasks into',path)
    if cmake:print('NOTE: existing custom commands may invoke CMake:',', '.join(cmake[:12]))
if __name__=='__main__':
    try:main()
    except (OSError,ValueError,subprocess.CalledProcessError) as e:sys.exit('Import failed: '+str(e))
