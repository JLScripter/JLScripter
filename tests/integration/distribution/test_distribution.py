"""Offline release/installer contracts plus installation of the real native runtime."""
import hashlib
import importlib.util
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import struct
import sys
import tarfile
import tempfile
import threading
import unittest
from unittest.mock import patch
import urllib.request
import zipfile

ROOT=Path(__file__).resolve().parents[3]


def module(name,path):
    spec=importlib.util.spec_from_file_location(name,ROOT/path)
    result=importlib.util.module_from_spec(spec);spec.loader.exec_module(result)
    return result


installer=module('jls_installer','installer/scripts/install_runtime.py')
packager=module('jls_packager','scripts/package_runtime.py')


class Distribution(unittest.TestCase):
    def setUp(self):
        self.work=tempfile.TemporaryDirectory(prefix='jls-distribution-')
        self.addCleanup(self.work.cleanup)
        self.directory=Path(self.work.name)

    @unittest.skipUnless(os.name == 'nt', 'Windows delete-sharing semantics')
    def test_windows_activation_recovers_only_after_reader_releases(self):
        root, stage = self.directory/'installed', self.directory/'incoming'
        root.mkdir()
        stage.mkdir()
        installed, incoming = root/'runtime.txt', stage/'runtime.txt'
        installed.write_text('previous', encoding='utf8')
        incoming.write_text('verified', encoding='utf8')

        with incoming.open('rb'):
            with self.assertRaises(installer.InstallError):
                installer.activate(stage, root, root/'bin', 'windows-x64', True)
            self.assertEqual(installed.read_text(encoding='utf8'), 'previous')
            self.assertEqual(incoming.read_text(encoding='utf8'), 'verified')

        with incoming.open('rb') as reader:
            release = threading.Timer(0.15, reader.close)
            release.start()
            try:
                installer.activate(stage, root, root/'bin', 'windows-x64', True)
            finally:
                release.join()
        self.assertEqual(installed.read_text(encoding='utf8'), 'verified')
        self.assertFalse(incoming.exists())

    def test_platform_detection(self):
        for system,machine,prefix,expected in [('win32','AMD64','','windows-x64'),('linux','x86_64','','linux-x64'),('linux','aarch64','','linux-arm64'),('linux','aarch64','/data/data/com.termux/files/usr','termux-arm64'),('darwin','arm64','','macos-arm64')]:
            with self.subTest(platform=expected),patch.object(installer.sys,'platform',system),patch.object(installer.platform,'machine',return_value=machine),patch.dict(os.environ,{'PREFIX':prefix},clear=True):
                self.assertEqual(installer.detect_platform(),expected)

    def test_termux_abi_cannot_be_relabelled_linux(self):
        def elf(loader):
            data=bytearray(256);data[:6]=b'\x7fELF\x02\x01'
            struct.pack_into('<H',data,18,183);struct.pack_into('<Q',data,32,64)
            struct.pack_into('<HH',data,54,56,1)
            struct.pack_into('<I',data,64,3);struct.pack_into('<Q',data,72,128)
            encoded=loader.encode()+b'\0';struct.pack_into('<Q',data,96,len(encoded));data[128:128+len(encoded)]=encoded
            return data
        binary=self.directory/'fixture-headers'
        binary.write_bytes(elf('/lib/ld-linux-aarch64.so.1'))
        installer.verify_binary(binary,'linux-arm64')
        with self.assertRaisesRegex(installer.InstallError,'Bionic'):installer.verify_binary(binary,'termux-arm64')
        binary.write_bytes(elf('/system/bin/linker64'))
        installer.verify_binary(binary,'termux-arm64')
        with self.assertRaises(installer.InstallError):installer.verify_binary(binary,'linux-arm64')

    def test_missing_login_is_actionable(self):
        with patch.dict(os.environ,{},clear=True),patch.object(installer.shutil,'which',return_value=None):
            with self.assertRaisesRegex(installer.InstallError,'gh auth login'):
                installer.token()

    def test_token_is_read_without_logging(self):
        with patch.dict(os.environ,{'GH_TOKEN':'unit-test-secret'},clear=True):
            self.assertEqual(installer.token(),'unit-test-secret')

    def test_invalid_token_never_appears_in_errors(self):
        with patch.dict(os.environ,{'GH_TOKEN':'private-value\r\ninvalid'},clear=True):
            try:installer.token()
            except installer.InstallError as error:self.assertNotIn('private-value',str(error))
            else:self.fail('Token com controle foi aceito')

    def test_authorization_not_forwarded_to_asset_host(self):
        request=urllib.request.Request('https://api.github.com/repos/owner/repo/releases/assets/1',headers={'Authorization':'Bearer unit-test-secret'})
        redirect=installer.SafeRedirect().redirect_request(request,None,302,'found',{},'https://release-assets.githubusercontent.com/file')
        self.assertIsNone(redirect.get_header('Authorization'))
        with self.assertRaises(installer.InstallError):
            installer.SafeRedirect().redirect_request(request,None,302,'found',{},'http://example.com/file')

    def test_archive_traversal_and_duplicate_paths(self):
        for payload in ['../outside','/outside','C:/outside','folder\\outside']:
            archive=self.directory/'bad.zip';out=self.directory/'out';out.mkdir(exist_ok=True)
            with zipfile.ZipFile(archive,'w') as bundle:bundle.writestr(payload.replace('\\','/'),b'data')
            if '\\' in payload:
                archive.write_bytes(archive.read_bytes().replace(payload.replace('\\','/').encode(),payload.encode()))
            with self.subTest(payload=payload),self.assertRaises(installer.InstallError):installer.extract(archive,out)
            self.assertFalse((self.directory/'outside').exists())
        archive=self.directory/'duplicate.zip'
        with zipfile.ZipFile(archive,'w') as bundle:
            bundle.writestr('a/file',b'1');bundle.writestr('a/./file',b'2')
        with self.assertRaises(installer.InstallError):installer.extract(archive,out)

    def test_zip_and_tar_links_are_rejected(self):
        archive=self.directory/'link.zip'
        with zipfile.ZipFile(archive,'w') as bundle:
            entry=zipfile.ZipInfo('link');entry.create_system=3;entry.external_attr=0o120777<<16;bundle.writestr(entry,'../outside')
        with self.assertRaises(installer.InstallError):installer.extract(archive,self.directory/'zipout')
        archive=self.directory/'link.tar.gz'
        with tarfile.open(archive,'w:gz') as bundle:
            entry=tarfile.TarInfo('link');entry.type=tarfile.SYMTYPE;entry.linkname='../outside';bundle.addfile(entry)
        with self.assertRaises(installer.InstallError):installer.extract(archive,self.directory/'tarout')

    def test_checksum_failure_preserves_installation(self):
        archive=self.directory/'a.zip';archive.write_bytes(b'archive')
        sums=self.directory/'SHA256SUMS.txt';sums.write_text('0'*64+'  a.zip\n')
        previous=self.directory/'previous';previous.mkdir();(previous/'keep.txt').write_text('old')
        with self.assertRaises(installer.InstallError):installer.install(archive,sums,previous,previous/'bin',installer.detect_platform(),no_path=True)
        self.assertEqual((previous/'keep.txt').read_text(),'old')

    def test_package_sanitizer_and_native_platform(self):
        for name in ['.env','.env.production','models/engine.gguf','sessions/chat.json','node_modules/module.js','__pycache__/file.pyc']:
            self.assertFalse(packager.allowed(Path(name)),name)
        for name in ['.env.example','core/settings.py','studio/index.html','studio/app.js','studio/style.css','data/catalog.jsonl']:
            self.assertTrue(packager.allowed(Path(name)),name)
        with patch.object(packager,'host_platform',return_value='windows-x64'):
            with self.assertRaisesRegex(ValueError,'nativo'):packager.package('unused.exe',self.directory,'termux-arm64')

    def test_install_lock_does_not_steal_other_install(self):
        root=self.directory/'install'
        with installer.install_lock(root):
            with self.assertRaisesRegex(installer.InstallError,'andamento'):
                with installer.install_lock(root):pass
        self.assertFalse((self.directory/'.install.install-lock').exists())

    def test_shell_entrypoints_parse(self):
        bash=shutil.which('bash')
        if sys.platform=='win32':
            bash=next((str(p) for p in [Path('C:/msys64/usr/bin/bash.exe'),Path('C:/Program Files/Git/bin/bash.exe')] if p.exists()),None)
        if not bash:self.skipTest('bash indisponivel neste host')
        for name in ['install.sh','install-termux.sh']:
            result=subprocess.run([bash,'-n',str(ROOT/'installer/scripts'/name)],capture_output=True,text=True,timeout=20)
            self.assertEqual(result.returncode,0,result.stderr)

    def test_workflow_private_and_termux_bionic(self):
        try:import yaml
        except ImportError:self.skipTest('PyYAML indisponivel; validacao YAML registrada apenas no host com dependencia')
        workflow=yaml.load((ROOT/'.github/workflows/release.yml').read_text(),Loader=yaml.BaseLoader)
        self.assertEqual(workflow['on']['workflow_dispatch']['inputs']['publish']['default'],'false')
        self.assertEqual(set(workflow['jobs']),{'native','termux','macos','release'})
        self.assertIn('github.event.repository.private',workflow['jobs']['release']['if'])
        commands='\n'.join(step.get('run','') for step in workflow['jobs']['termux']['steps'])
        self.assertIn('termux/termux-docker:aarch64',commands)
        self.assertIn('readonly',commands)
        self.assertNotIn('archive/refs/heads',commands)


class NativeInstallation(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        suffix='.exe' if sys.platform=='win32' else ''
        cls.binary=Path(os.environ.get('JLS_TEST_EXE',ROOT/('build/jls'+suffix))).resolve()
        if not cls.binary.is_file():raise unittest.SkipTest('Build nativo ausente')
        cls.temp=tempfile.TemporaryDirectory(prefix='jls-native-package-')
        cls.directory=Path(cls.temp.name)
        cls.target=installer.detect_platform()
        cls.archive=packager.package(cls.binary,cls.directory/'packages',cls.target)
        cls.checksums=Path(str(cls.archive)+'.sha256')

    @classmethod
    def tearDownClass(cls):
        if hasattr(cls,'temp'):cls.temp.cleanup()

    def fresh_destination(self):
        temp=tempfile.TemporaryDirectory(prefix='jls-install-real-')
        self.addCleanup(temp.cleanup)
        root=Path(temp.name)/'JLScript com espaços'
        return root,root/'bin' if self.target.startswith('windows-') else Path(temp.name)/'commands'

    def test_real_install_and_array_program(self):
        root,bin_dir=self.fresh_destination()
        exe=installer.install(self.archive,self.checksums,root,bin_dir,self.target,no_path=True)
        script=root/'arrays.jls';script.write_text('va a=[1]\na.adicionar(2,3,4)\na.remover(1,3)\nmostrar(a)',encoding='utf8')
        result=subprocess.run([str(exe),'--no-color','run',str(script)],capture_output=True,text=True,encoding='utf8',timeout=20,env=os.environ|{'JLS_NO_UPDATE_CHECK':'1'})
        self.assertEqual(result.returncode,0,result.stdout+result.stderr)
        self.assertEqual(result.stdout.strip(),'[2, 4]')
        package_root=root if self.target.startswith('windows-') else (root/'current').resolve()
        self.assertTrue((package_root/'tools/JLS_AI/main.py').is_file())
        self.assertTrue((package_root/'tools/JLS_AI/studio/public/index.html').is_file())
        self.assertFalse((package_root/'tools/JLS_AI/.env').exists())
        self.assertFalse((package_root/'src').exists())

    def test_update_preserves_user_env_and_model(self):
        root,bin_dir=self.fresh_destination()
        installer.install(self.archive,self.checksums,root,bin_dir,self.target,no_path=True)
        actual=root if self.target.startswith('windows-') else (root/'current').resolve()
        env=actual/'tools/JLS_AI/.env';env.write_text('PRIVATE_TEST_VALUE=preserved\n')
        model=actual/'tools/JLS_AI/models/user.gguf';model.parent.mkdir(exist_ok=True);model.write_bytes(b'user-model-data')
        installer.install(self.archive,self.checksums,root,bin_dir,self.target,no_path=True)
        actual=root if self.target.startswith('windows-') else (root/'current').resolve()
        self.assertEqual((actual/'tools/JLS_AI/.env').read_text(),'PRIVATE_TEST_VALUE=preserved\n')
        self.assertEqual((actual/'tools/JLS_AI/models/user.gguf').read_bytes(),b'user-model-data')

    def test_wrong_platform_rejected_before_mutation(self):
        stage=self.directory/'inspect';stage.mkdir(exist_ok=True)
        installer.extract(self.archive,stage)
        with self.assertRaisesRegex(installer.InstallError,'plataforma'):
            installer.validate(stage,'not-the-host')

    @unittest.skipUnless(sys.platform=='win32','PowerShell Windows somente')
    def test_release_metadata_in_fresh_directory(self):
        root,_=self.fresh_destination()
        root.mkdir(parents=True)
        shutil.copy2(ROOT/'installer/version.json',root/'version.json')
        assets=root/'assets';assets.mkdir()
        shutil.copy2(self.archive,assets/self.archive.name)
        for name in ['install_runtime.py','install.sh','install-termux.sh','install-windows.ps1']:
            shutil.copy2(ROOT/'installer/scripts'/name,assets/name)
        result=subprocess.run(['powershell.exe','-NoProfile','-ExecutionPolicy','Bypass','-File',str(ROOT/'installer/scripts/Sync-ReleaseMetadata.ps1'),'-InstallerRoot',str(root),'-AssetDirectory',str(assets)],capture_output=True,text=True,encoding='utf8',errors='replace',timeout=30)
        self.assertEqual(result.returncode,0,result.stdout+result.stderr)
        release=json.loads((root/'release-assets.json').read_text(encoding='utf-8-sig'))
        self.assertEqual(release['access'],'private')
        self.assertEqual(len(release['assets']),5)
        self.assertEqual(len(release['platforms']),1)
        self.assertEqual(release['platforms'][0]['platform'],'windows-x64-portable')
        installer.verify_checksum(self.archive,assets/'SHA256SUMS.txt')
        self.assertTrue((root/'versions/history.json').is_file())

    @unittest.skipUnless(sys.platform=='win32','PowerShell Windows somente')
    def test_powershell_installer_offline_real(self):
        root,_=self.fresh_destination()
        powershell=shutil.which('powershell.exe')
        if not powershell:self.skipTest('Windows PowerShell ausente')
        # Exercise the downloaded standalone wrapper; only gh transport is a fixture.
        standalone=root.parent/'bootstrap';standalone.mkdir()
        wrapper=standalone/'install-windows.ps1';shutil.copy2(ROOT/'installer/scripts/install-windows.ps1',wrapper)
        fixture=root.parent/'github-fixture';fixture.mkdir()
        helper=fixture/'install_runtime.py';shutil.copy2(ROOT/'installer/scripts/install_runtime.py',helper)
        (fixture/'SHA256SUMS.txt').write_text(installer.sha256(helper)+'  install_runtime.py\n',encoding='ascii')
        fake_bin=root.parent/'fixture-bin';fake_bin.mkdir()
        (fake_bin/'gh.ps1').write_text('''$Arguments = @($args)
$destination = $Arguments[[Array]::IndexOf($Arguments,'--dir')+1]
Copy-Item -LiteralPath (Join-Path $env:JLS_FIXTURE_ASSETS 'install_runtime.py'),(Join-Path $env:JLS_FIXTURE_ASSETS 'SHA256SUMS.txt') -Destination $destination
$global:LASTEXITCODE = 0
''',encoding='utf8')
        env=os.environ|{'PATH':str(fake_bin)+os.pathsep+os.environ.get('PATH',''),'JLS_FIXTURE_ASSETS':str(fixture)}
        result=subprocess.run([powershell,'-NoProfile','-ExecutionPolicy','Bypass','-File',str(wrapper),'-ArchivePath',str(self.archive),'-ChecksumPath',str(self.checksums),'-InstallDirectory',str(root),'-NoPath'],capture_output=True,text=True,encoding='utf8',errors='replace',timeout=90,env=env)
        self.assertEqual(result.returncode,0,result.stdout+result.stderr)
        self.assertTrue((root/'bin/jls.exe').is_file())


if __name__=='__main__':unittest.main(verbosity=2)
