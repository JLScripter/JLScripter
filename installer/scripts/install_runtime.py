#!/usr/bin/env python3
"""Authenticated private GitHub release installer for Windows, Linux and Termux."""
import argparse
import contextlib
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import platform
import re
import shutil
import shlex
import stat
import struct
import subprocess
import sys
import tarfile
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid
import zipfile

REPOSITORY = 'JLScripter/JLScripter'
MAX_BYTES = 512 * 1024 * 1024


class InstallError(Exception):
    pass


def verify_binary(path,target):
    with Path(path).open('rb') as stream:
        data=stream.read(1024*1024)
    arch=None
    if target.startswith('windows-'):
        if data[:2]!=b'MZ' or len(data)<64:
            raise InstallError('Pacote Windows nao contem executavel PE.')
        offset=struct.unpack_from('<I',data,60)[0]
        if offset+6>len(data) or data[offset:offset+4]!=b'PE\0\0':
            raise InstallError('Cabecalho PE invalido.')
        arch={0x8664:'x64',0xaa64:'arm64'}.get(struct.unpack_from('<H',data,offset+4)[0])
    elif target.startswith(('linux-','termux-')):
        if data[:4]!=b'\x7fELF' or len(data)<64 or data[4]!=2 or data[5] not in (1,2):
            raise InstallError('Pacote exige executavel ELF 64-bit nativo.')
        endian='<' if data[5]==1 else '>'
        arch={62:'x64',183:'arm64'}.get(struct.unpack_from(endian+'H',data,18)[0])
        offset=struct.unpack_from(endian+'Q',data,32)[0]
        size,count=struct.unpack_from(endian+'HH',data,54)
        if size<56 or count>128 or offset+size*count>len(data):
            raise InstallError('Cabecalhos ELF invalidos.')
        loader=''
        for i in range(count):
            at=offset+size*i
            if struct.unpack_from(endian+'I',data,at)[0]==3:
                start=struct.unpack_from(endian+'Q',data,at+8)[0]
                length=struct.unpack_from(endian+'Q',data,at+32)[0]
                if length>4096 or start+length>len(data):raise InstallError('Loader ELF invalido.')
                loader=data[start:start+length].rstrip(b'\0').decode('ascii','strict')
        android=loader.startswith(('/system/','/apex/')) and loader.endswith('linker64')
        if target.startswith('termux-') and not android:
            raise InstallError('Termux exige Bionic/Android; um binario Linux glibc nao pode ser renomeado.')
        if target.startswith('linux-') and (android or 'ld-linux' not in loader):
            raise InstallError('O canal Linux preparado exige ELF glibc; Android/musl precisam de outro pacote.')
    elif target.startswith('macos-'):
        endian='<' if data[:4]==b'\xcf\xfa\xed\xfe' else '>' if data[:4]==b'\xfe\xed\xfa\xcf' else None
        if not endian or len(data)<32:raise InstallError('Pacote exige Mach-O 64-bit nativo.')
        arch={0x01000007:'x64',0x0100000c:'arm64'}.get(struct.unpack_from(endian+'I',data,4)[0])
    if arch!=target.rsplit('-',1)[-1]:
        raise InstallError('Arquitetura do executavel nao corresponde ao pacote.')


def detect_platform():
    machine = platform.machine().lower()
    arch = {'amd64':'x64', 'x86_64':'x64', 'aarch64':'arm64', 'arm64':'arm64'}.get(machine)
    if not arch:
        raise InstallError('Arquitetura nao suportada: '+machine)
    if sys.platform == 'win32':
        osname = 'windows'
    elif sys.platform == 'darwin':
        osname = 'macos'
    elif sys.platform.startswith('linux'):
        osname = 'termux' if os.environ.get('TERMUX_VERSION') or os.environ.get('PREFIX','').startswith('/data/') else 'linux'
    else:
        raise InstallError('Sistema nao suportado: '+sys.platform)
    return osname+'-'+arch


def token():
    value = os.environ.get('GH_TOKEN') or os.environ.get('GITHUB_TOKEN')
    if value:
        if any(ord(c)<32 for c in value):
            raise InstallError('Token do ambiente contem caracteres invalidos; confira o valor sem expo-lo no terminal.')
        return value.strip()
    if shutil.which('gh'):
        result = subprocess.run(['gh','auth','token','--hostname','github.com'], capture_output=True, text=True, timeout=20)
        if result.returncode == 0 and result.stdout.strip():
            return result.stdout.strip()
    raise InstallError('Repositorio privado: execute gh auth login ou defina GH_TOKEN no ambiente. Nao escreva tokens no comando/arquivo.')


class SafeRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, request, fp, code, msg, headers, url):
        parsed = urllib.parse.urlparse(url)
        host = parsed.hostname or ''
        if parsed.scheme != 'https' or not (host == 'github.com' or host.endswith('.githubusercontent.com') or host == 'api.github.com'):
            raise InstallError('Redirecionamento de download rejeitado.')
        redirected = super().redirect_request(request, fp, code, msg, headers, url)
        if redirected and parsed.netloc != urllib.parse.urlparse(request.full_url).netloc:
            redirected.remove_header('Authorization')
        return redirected


def request(url, auth, destination=None):
    if not url.startswith('https://api.github.com/repos/'):
        raise InstallError('Endpoint GitHub invalido.')
    headers = {'Authorization':'Bearer '+auth, 'User-Agent':'JLScript-Installer', 'X-GitHub-Api-Version':'2022-11-28',
               'Accept':'application/octet-stream' if destination else 'application/vnd.github+json'}
    opener = urllib.request.build_opener(SafeRedirect())
    try:
        with opener.open(urllib.request.Request(url, headers=headers), timeout=90) as response:
            if destination:
                count = 0
                with Path(destination).open('wb') as stream:
                    while chunk := response.read(1024*1024):
                        count += len(chunk)
                        if count > MAX_BYTES:
                            raise InstallError('Download maior que 512 MiB.')
                        stream.write(chunk)
                return None
            data = response.read(4*1024*1024+1)
            if len(data) > 4*1024*1024:
                raise InstallError('Metadados da release excessivos.')
            return json.loads(data)
    except urllib.error.HTTPError as error:
        raise InstallError(f'GitHub HTTP {error.code}: confira acesso ao repositorio e se a release/pacote foi publicada.') from None
    except (urllib.error.URLError, TimeoutError, ValueError):
        raise InstallError('Falha de rede ou resposta invalida do GitHub; nenhuma instalacao foi alterada.') from None


def release_download(repository, version, target, directory):
    if not re.fullmatch(r'[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+', repository):
        raise InstallError('Repositorio deve ter formato dono/nome.')
    if version != 'latest' and not re.fullmatch(r'v?[0-9]+\.[0-9]+\.[0-9]+(?:[-+][A-Za-z0-9.-]+)?', version):
        raise InstallError('Versao invalida.')
    base = 'https://api.github.com/repos/'+repository
    suffix = '/releases/latest' if version == 'latest' else '/releases/tags/'+(version if version.startswith('v') else 'v'+version)
    auth = token()
    release = request(base+suffix, auth)
    tag = release.get('tag_name','')
    if not re.fullmatch(r'v?[0-9]+\.[0-9]+\.[0-9]+(?:[-+][A-Za-z0-9.-]+)?', tag):
        raise InstallError('Tag de release invalida.')
    name = f'JLScript-{tag.removeprefix("v")}-{target}.zip' if target.startswith('windows-') else f'jls-{target}.tar.gz'
    assets = {a['name']:a for a in release.get('assets',[]) if isinstance(a,dict) and isinstance(a.get('name'),str)}
    for required in (name, 'SHA256SUMS.txt'):
        if required not in assets or not isinstance(assets[required].get('id'),int):
            raise InstallError('Pacote nativo ainda nao publicado: '+required+'. Nao sera substituido por pacote de outra plataforma.')
        request(base+'/releases/assets/'+str(assets[required]['id']), auth, directory/required)
    return directory/name, directory/'SHA256SUMS.txt', tag.removeprefix('v')


def sha256(path):
    digest = hashlib.sha256()
    with Path(path).open('rb') as stream:
        for chunk in iter(lambda:stream.read(1024*1024),b''):
            digest.update(chunk)
    return digest.hexdigest()


def verify_checksum(archive, checksums):
    if Path(checksums).stat().st_size > 1024*1024:
        raise InstallError('Arquivo de checksums excessivo.')
    matches = []
    for line in Path(checksums).read_text(encoding='utf-8-sig').splitlines():
        m = re.fullmatch(r'([a-fA-F0-9]{64})\s+\*?(.+)',line.strip())
        if m and m[2] == Path(archive).name:
            matches.append(m[1].lower())
    if len(matches) != 1 or matches[0] != sha256(archive):
        raise InstallError('SHA-256 ausente, duplicado ou incorreto; instalacao cancelada.')


def safe_path(root, name):
    if '\\' in name or ':' in name or any(ord(c)<32 for c in name):
        raise InstallError('Caminho de pacote invalido.')
    relative = PurePosixPath(name)
    if relative.is_absolute() or '..' in relative.parts or not relative.parts:
        raise InstallError('Caminho de pacote fora do destino.')
    for part in relative.parts:
        if part.endswith((' ', '.')) or re.search(r'[<>"|?*]', part) or re.fullmatch(r'(?i:CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³])', part.split('.')[0]):
            raise InstallError('Nome de arquivo reservado ou ambiguo.')
    target = root.joinpath(*relative.parts)
    if not target.resolve().is_relative_to(root.resolve()):
        raise InstallError('Caminho de pacote fora do destino.')
    return target


def extract(archive, directory):
    total, count, seen = 0, 0, set()
    def target(name, size):
        nonlocal total,count
        count += 1
        total += size
        path = safe_path(directory,name)
        key = str(path).casefold() if sys.platform == 'win32' else str(path)
        if key in seen or count>20000 or total>MAX_BYTES or size<0:
            raise InstallError('Pacote duplicado ou maior que os limites de extracao.')
        seen.add(key)
        return path
    if zipfile.is_zipfile(archive):
        with zipfile.ZipFile(archive) as bundle:
            for item in bundle.infolist():
                mode = item.external_attr >> 16
                if stat.S_ISLNK(mode):
                    raise InstallError('Links nao sao permitidos no pacote.')
                path = target(item.orig_filename,item.file_size)
                if item.is_dir():
                    path.mkdir(parents=True,exist_ok=True)
                else:
                    path.parent.mkdir(parents=True,exist_ok=True)
                    with bundle.open(item) as source, path.open('xb') as dest:
                        shutil.copyfileobj(source,dest)
    else:
        with tarfile.open(archive,'r:gz') as bundle:
            for item in bundle:
                if not (item.isfile() or item.isdir()):
                    raise InstallError('Links/dispositivos nao sao permitidos no pacote.')
                path = target(item.name,item.size)
                if item.isdir():
                    path.mkdir(parents=True,exist_ok=True)
                else:
                    path.parent.mkdir(parents=True,exist_ok=True)
                    with bundle.extractfile(item) as source, path.open('xb') as dest:
                        shutil.copyfileobj(source,dest)
                    path.chmod(item.mode & 0o755)


def validate(directory, target, version=None):
    manifest = json.loads((directory/'runtime-manifest.json').read_text(encoding='utf8'))
    if manifest.get('layoutVersion')!=1 or manifest.get('product')!='JLScript' or manifest.get('platform')!=target:
        raise InstallError('Produto, plataforma ou layout do pacote incompativel.')
    actual = manifest.get('version','')
    if not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+(?:[-+][A-Za-z0-9.-]+)?',actual) or (version and actual!=version):
        raise InstallError('Versao do pacote diverge da release.')
    files = manifest.get('files',{})
    if not isinstance(files,dict) or not files or len(files)>20000:
        raise InstallError('Inventario do pacote invalido.')
    for name,expected in files.items():
        item = safe_path(directory,name)
        if not isinstance(expected,str) or not re.fullmatch('[a-f0-9]{64}',expected) or not item.is_file() or sha256(item)!=expected:
            raise InstallError('Integridade interna do pacote invalida: '+name)
    actual_files = {p.relative_to(directory).as_posix() for p in directory.rglob('*') if p.is_file()}
    top={'bin','lib','tools','docs','licenses','examples','VERSION.json','runtime-manifest.json'}
    if any(PurePosixPath(name).parts[0] not in top for name in actual_files):
        raise InstallError('Diretorio reservado ou desconhecido no pacote.')
    if actual_files != set(files)|{'runtime-manifest.json'}:
        raise InstallError('Arquivos nao inventariados no pacote.')
    exe = 'bin/jls.exe' if target.startswith('windows-') else 'bin/jls'
    if manifest.get('executable')!=exe or exe not in files:
        raise InstallError('Executavel do pacote invalido.')
    executable = directory/exe
    verify_binary(executable,target)
    executable.chmod(0o755)
    if target.startswith('windows-'):
        # The loader or a scanner can retain an image handle after the process
        # exits. Exercise an identical bin directory outside the activation tree.
        with tempfile.TemporaryDirectory(prefix='jls-verify-', ignore_cleanup_errors=True) as probe:
            probe_root = Path(probe)
            shutil.copytree(executable.parent, probe_root/'bin')
            smoke_runtime(probe_root/exe, probe_root, actual)
    else:
        smoke_runtime(executable, directory, actual)
    return manifest


def smoke_runtime(executable, work, actual):
    env = os.environ|{'JLS_NO_UPDATE_CHECK':'1'}
    result = subprocess.run([str(executable),'--version'],capture_output=True,text=True,encoding='utf8',timeout=30,env=env)
    if result.returncode or result.stdout.strip()!='JLScript '+actual:
        raise InstallError('O executavel nao funciona neste sistema/dependencias ou diverge da versao.')
    smoke = work/'install-smoke.jls'
    try:
        smoke.write_text('va a=[1]\na.adicionar(2,3)\na.remover(1,3)\nmostrar(a)\n',encoding='utf8')
        result = subprocess.run([str(executable),'--no-color','run',str(smoke)],capture_output=True,text=True,encoding='utf8',timeout=30,env=env)
        if result.returncode or result.stdout.strip()!='[2]':
            raise InstallError('O teste real .jls do pacote falhou; instalacao anterior preservada.')
    finally:
        smoke.unlink(missing_ok=True)


def defaults(target):
    if target.startswith('windows-'):
        root=Path(os.environ.get('LOCALAPPDATA',Path.home()/'AppData/Local'))/'Programs/JLScript'
        return root,root/'bin'
    if target.startswith('termux-'):
        prefix=Path(os.environ.get('PREFIX','/data/data/com.termux/files/usr'))
        return prefix/'opt/jlscript',prefix/'bin'
    return Path.home()/'.local/share/jlscript',Path.home()/'.local/bin'


def rename_windows_entry(source, destination):
    # Image validation has exited, but a Windows reader can still have a
    # temporary handle open. Keep the same atomic rename and bound retries.
    deadline = time.monotonic() + 1
    while True:
        try:
            source.rename(destination)
            return
        except PermissionError as error:
            if getattr(error, 'winerror', None) not in (5, 32, 33) or time.monotonic() >= deadline:
                raise
            time.sleep(0.05)


def activate(stage, root, bin_dir, target, no_path):
    root.mkdir(parents=True,exist_ok=True)
    # Refuse unexpected links at the installation root; preserve user data/config.
    if root.is_symlink():
        raise InstallError('Raiz de instalacao nao pode ser link simbolico.')
    if target.startswith('windows-'):
        if (root/'backups').is_symlink():
            raise InstallError('Pasta de backups nao pode ser link simbolico.')
        backup=root/'backups'/('install-'+uuid.uuid4().hex)
        backup.mkdir(parents=True)
        moved,new=[],[]
        try:
            for entry in list(stage.iterdir()):
                old=root/entry.name
                if old.exists() or old.is_symlink():
                    rename_windows_entry(old, backup/entry.name)
                    moved.append(entry.name)
                rename_windows_entry(entry, old)
                new.append(entry.name)
            if not no_path:
                import winreg
                with winreg.CreateKey(winreg.HKEY_CURRENT_USER,'Environment') as key:
                    try: value,kind=winreg.QueryValueEx(key,'Path')
                    except FileNotFoundError:value,kind='',winreg.REG_EXPAND_SZ
                    if str(bin_dir).casefold() not in [p.casefold() for p in value.split(';')]:
                        winreg.SetValueEx(key,'Path',0,kind,value.rstrip(';')+';'+str(bin_dir))
                # Notify Explorer/new terminals; the PowerShell wrapper also updates its own PATH.
                try:
                    import ctypes
                    result=ctypes.c_size_t()
                    notify=ctypes.windll.user32.SendMessageTimeoutW
                    notify.argtypes=[ctypes.c_void_p,ctypes.c_uint,ctypes.c_size_t,ctypes.c_wchar_p,ctypes.c_uint,ctypes.c_uint,ctypes.POINTER(ctypes.c_size_t)]
                    notify(0xffff,0x1a,0,'Environment',2,3000,ctypes.byref(result))
                except OSError:
                    pass
        except BaseException as error:
            for name in reversed(new):
                rename_windows_entry(root/name, stage/name)
            for name in reversed(moved):
                rename_windows_entry(backup/name, root/name)
            if isinstance(error,(KeyboardInterrupt,SystemExit)):
                raise
            raise InstallError('Nao foi possivel ativar o runtime. Feche sessoes jls; a instalacao anterior foi restaurada.') from None
        return root/'bin/jls.exe'
    active=root/'current'
    if active.exists() and not active.is_symlink():
        raise InstallError('current existe e nao e link; preserve a instalacao anterior manualmente.')
    releases=root/'releases'
    if releases.is_symlink():
        raise InstallError('Pasta releases nao pode ser link simbolico.')
    releases.mkdir(exist_ok=True)
    release=releases/uuid.uuid4().hex
    stage.rename(release)
    bin_dir.mkdir(parents=True,exist_ok=True)
    link=bin_dir/'jls'
    if link.exists() and not link.is_symlink():
        shutil.copy2(link,root/('jls-before-'+uuid.uuid4().hex))
    pending=bin_dir/('.jls-'+uuid.uuid4().hex)
    pending.symlink_to(release/'bin/jls')
    current=root/('.current-'+uuid.uuid4().hex)
    current.symlink_to(release,target_is_directory=True)
    previous=os.readlink(active) if active.is_symlink() else None
    committed=False
    try:
        os.replace(current,active);committed=True
        os.replace(pending,link)
    except BaseException as error:
        if committed:
            if previous is None:
                active.unlink()
            else:
                current.symlink_to(previous,target_is_directory=True)
                os.replace(current,active)
        if isinstance(error,(KeyboardInterrupt,SystemExit)):
            raise
        raise InstallError('Nao foi possivel ativar os links. O runtime anterior foi preservado.') from None
    finally:
        pending.unlink(missing_ok=True);current.unlink(missing_ok=True)
    return link


def preserve_user_files(root, stage):
    previous=root
    if (root/'current').is_symlink():
        previous=(root/'current').resolve()
        if not previous.is_relative_to(root.resolve()):
            raise InstallError('O link current da instalacao anterior aponta para fora da raiz.')
    manifest=previous/'runtime-manifest.json'
    managed=set()
    if manifest.is_file():
        try:
            managed=set(json.loads(manifest.read_text(encoding='utf8'))['files'])
        except (ValueError,KeyError,TypeError):
            raise InstallError('Inventario da instalacao anterior invalido; arquivos preservados sem atualizar.') from None
    for folder in ('tools','lib','docs','examples','licenses','bin'):
        source=previous/folder
        if not source.is_dir():
            continue
        for item in source.rglob('*'):
            relative=item.relative_to(previous)
            if item.is_symlink():
                raise InstallError('Instalacao anterior possui links em dados do usuario; preserve-os manualmente antes de atualizar.')
            if not item.is_file() or relative.as_posix() in managed or (stage/relative).exists():
                continue
            destination=stage/relative
            destination.parent.mkdir(parents=True,exist_ok=True)
            # Large user model files stay local; hard links avoid duplicating gigabytes.
            if item.suffix.lower() in {'.gguf','.safetensors','.onnx'}:
                try:
                    os.link(item,destination)
                    continue
                except OSError:
                    pass
            shutil.copy2(item,destination)


def configure_unix_path(bin_dir, no_path):
    if no_path or str(bin_dir) in os.environ.get('PATH','').split(os.pathsep):
        return
    shell=Path(os.environ.get('SHELL','bash')).name
    home=Path.home()
    profile=home/('.zshrc' if shell=='zsh' else '.bashrc' if shell=='bash' else '.profile')
    if shell not in {'bash','sh','dash','zsh'}:
        print('Configure o PATH no seu shell: '+str(bin_dir))
        return
    marker='# JLScript private runtime'
    try:
        content=profile.read_text(encoding='utf8') if profile.exists() else ''
        command='export PATH='+shlex.quote(str(bin_dir))+':"$PATH"'
        if command not in content:
            with profile.open('a',encoding='utf8') as stream:
                stream.write('\n'+marker+'\n'+command+'\n')
        print('Abra outro terminal ou execute: '+command)
    except OSError:
        print('Runtime instalado; adicione manualmente ao PATH: '+str(bin_dir))


def install(archive, checksums, root, bin_dir, target, version=None, no_path=False):
    verify_checksum(archive,checksums)
    root,bin_dir=Path(root).absolute(),Path(bin_dir).absolute()
    if root==Path(root.anchor) or root==Path.home() or root.is_symlink() or (hasattr(root,'is_junction') and root.is_junction()):
        raise InstallError('Escolha uma pasta propria para instalar o JLScript, sem links na raiz.')
    if target.startswith('windows-') and bin_dir!=root/'bin':
        raise InstallError('No Windows, --bin-dir deve corresponder a --install-dir/bin.')
    root.parent.mkdir(parents=True,exist_ok=True)
    with install_lock(root), tempfile.TemporaryDirectory(prefix='.jls-stage-',dir=root.parent) as directory:
        stage=Path(directory)
        extract(archive,stage)
        validate(stage,target,version)
        preserve_user_files(root,stage)
        exe=activate(stage,root,bin_dir,target,no_path)
    if not target.startswith('windows-'):
        configure_unix_path(bin_dir,no_path)
    print('JLScript instalada e teste .jls aprovado: '+str(exe))
    return exe


@contextlib.contextmanager
def install_lock(root):
    lock=root.parent/('.'+root.name+'.install-lock')
    try:
        lock.mkdir(mode=0o700)
    except FileExistsError:
        raise InstallError('Outra instalacao esta em andamento. Confira o bloqueio local: '+str(lock)) from None
    try:
        yield
    finally:
        lock.rmdir()


def main():
    if sys.version_info<(3,10):
        raise SystemExit('[JLS] O instalador requer Python 3.10+.')
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--repository',default=REPOSITORY)
    parser.add_argument('--version',default='latest')
    parser.add_argument('--archive',type=Path)
    parser.add_argument('--checksums',type=Path)
    parser.add_argument('--install-dir',type=Path)
    parser.add_argument('--bin-dir',type=Path)
    parser.add_argument('--no-path',action='store_true')
    args=parser.parse_args()
    try:
        target=detect_platform();root,bin_dir=defaults(target)
        if args.install_dir and (target.startswith('windows-') or args.no_path) and not args.bin_dir:
            bin_dir=args.install_dir/'bin'
        if bool(args.archive)!=bool(args.checksums):
            raise InstallError('--archive e --checksums devem ser usados juntos.')
        with tempfile.TemporaryDirectory(prefix='jls-download-') as directory:
            if args.archive:
                archive,checksums,version=args.archive,args.checksums,(None if args.version == 'latest' else args.version.removeprefix('v'))
            else:
                archive,checksums,version=release_download(args.repository,args.version,target,Path(directory))
            install(archive,checksums,args.install_dir or root,args.bin_dir or bin_dir,target,version,args.no_path)
    except (InstallError,OSError,ValueError,subprocess.SubprocessError,zipfile.BadZipFile,tarfile.TarError) as error:
        parser.exit(1,'[JLS] '+str(error)+'\n')


if __name__=='__main__':
    main()
