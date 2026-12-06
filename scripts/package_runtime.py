#!/usr/bin/env python3
"""Build a sanitized, native runtime bundle. Never builds/publishes source archives."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def host_platform():
    machine = platform.machine().lower()
    arch = {'amd64': 'x64', 'x86_64': 'x64', 'aarch64': 'arm64', 'arm64': 'arm64'}.get(machine)
    if not arch:
        raise ValueError('Arquitetura sem pacote: ' + machine)
    if sys.platform == 'win32':
        system = 'windows'
    elif sys.platform == 'darwin':
        system = 'macos'
    elif sys.platform.startswith('linux'):
        system = 'termux' if os.environ.get('TERMUX_VERSION') or os.environ.get('PREFIX', '').startswith('/data/') else 'linux'
    else:
        raise ValueError('Sistema sem pacote: ' + sys.platform)
    return system + '-' + arch


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest() if hasattr(hashlib, 'file_digest') else hashlib.sha256(stream.read()).hexdigest()


def allowed(path):
    blocked = {'__pycache__', '.git', 'node_modules', '.venv', 'venv', '.pytest_cache', 'tests', 'test', 'sessions', 'cache', 'logs'}
    return not any(p in blocked for p in path.parts) and (
        path.name == '.env.example' or not path.name.lower().startswith('.env')) and path.suffix.lower() in {'.py', '.json', '.jsonl', '.jls', '.md', '.txt', '.mjs', '.ps1', '.sh', '.example', '.js', '.css', '.html', '.svg', '.png', '.ico', '.bat'}


def copy_tree(source, destination):
    if not source.is_dir():
        return
    for item in sorted(source.rglob('*')):
        relative = item.relative_to(source)
        if not allowed(relative):
            continue
        if item.is_symlink():
            raise ValueError('Link nao permitido no pacote: ' + str(relative))
        if item.is_file():
            target = destination / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(item, target)


def package(binary, output, target=None, root=ROOT):
    binary, output = Path(binary).resolve(), Path(output).resolve()
    current = host_platform()
    target = target or current
    if target != current:
        raise ValueError(f'Pacote exige build/teste nativo: host {current}, alvo {target}.')
    metadata = json.loads((root / 'installer/version.json').read_text(encoding='utf-8-sig'))
    if target not in metadata['platforms']:
        raise ValueError('Plataforma nao registrada: ' + target)
    spec=importlib.util.spec_from_file_location('jls_bundle_validator',root/'installer/scripts/install_runtime.py')
    validator=importlib.util.module_from_spec(spec);spec.loader.exec_module(validator)
    try:
        validator.verify_binary(binary,target)
    except validator.InstallError as error:
        raise ValueError(str(error)) from None
    result = subprocess.run([str(binary), '--version'], capture_output=True, text=True, encoding='utf8', timeout=20, check=True)
    if result.stdout.strip() != 'JLScript ' + metadata['version']:
        raise ValueError('Versao do binario diverge de installer/version.json.')
    name = (f"JLScript-{metadata['version']}-{target}.zip" if target.startswith('windows-') else f'jls-{target}.tar.gz')
    with tempfile.TemporaryDirectory(prefix='jls-package-') as directory:
        stage = Path(directory)
        (stage / 'bin').mkdir()
        exe = 'jls.exe' if target.startswith('windows-') else 'jls'
        shutil.copy2(binary, stage / 'bin' / exe)
        (stage / 'bin' / exe).chmod(0o755)
        if target.startswith('windows-'):
            for dependency in binary.parent.glob('*.dll'):
                shutil.copy2(dependency, stage / 'bin' / dependency.name)
        copy_tree(root / 'libs', stage / 'lib')
        copy_tree(root / 'JLS_AI', stage / 'tools/JLS_AI')
        for folder in ('cli', 'shared'):
            copy_tree(root / 'jls-registrer' / folder, stage / 'tools/jls-registrer' / folder)
        copy_tree(root / 'examples/basics', stage / 'examples/basics')
        copy_tree(root / 'examples/collections-v2', stage / 'examples/collections-v2')
        copy_tree(root / 'examples/calc', stage / 'examples/calc')
        for source, destination in [('README.md','docs/README.md'), ('LICENSE','licenses/JLScript-LICENSE.txt'),
                                    ('installer/version.json','VERSION.json'),
                                    ('installer/scripts/install_runtime.py','tools/install_runtime.py')]:
            dest = stage / destination
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(root / source, dest)
        if target.startswith('windows-') and (root/'third_party/webview2/LICENSE.txt').is_file():
            shutil.copy2(root/'third_party/webview2/LICENSE.txt', stage/'licenses/WebView2-LICENSE.txt')
        manifest = {'layoutVersion': 1, 'product': 'JLScript', 'version': metadata['version'], 'build': metadata['build'],
                    'platform': target, 'executable': 'bin/' + exe, 'files': {},
                    'systemDependencies': [] if target.startswith('windows-') else ['openssl', 'libarchive', 'libcurl', 'zlib'],
                    'optionalTools': {'JLS_AI': 'Python 3.10+', 'Registry': 'Node.js 24+'}}
        for item in sorted(stage.rglob('*')):
            if item.is_file():
                manifest['files'][item.relative_to(stage).as_posix()] = digest(item)
        (stage/'runtime-manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2)+'\n', encoding='utf8')
        # Keep directory creation next to the write, after resource staging.
        output.mkdir(parents=True, exist_ok=True)
        archive = output / name
        pending = output / (name+'.partial')
        try:
            if name.endswith('.zip'):
                with zipfile.ZipFile(pending, 'w', zipfile.ZIP_DEFLATED) as bundle:
                    for item in sorted(stage.rglob('*')):
                        if item.is_file():
                            bundle.write(item, item.relative_to(stage).as_posix())
            else:
                with tarfile.open(pending, 'w:gz') as bundle:
                    for item in sorted(stage.rglob('*')):
                        if item.is_file():
                            bundle.add(item, arcname=item.relative_to(stage).as_posix(), recursive=False)
            pending.replace(archive)
        finally:
            pending.unlink(missing_ok=True)
        (output/(name+'.sha256')).write_text(digest(archive)+'  '+name+'\n', encoding='ascii')
        return archive


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary', required=True)
    parser.add_argument('--output', default=str(ROOT/'installer/output'))
    parser.add_argument('--platform')
    args = parser.parse_args()
    try:
        print(package(args.binary, args.output, args.platform))
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        parser.exit(1, '[JLS] Falha ao empacotar: '+str(error)+'\n')


if __name__ == '__main__':
    main()
