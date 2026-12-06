"""Offline real .jls contracts, physical files, encodings, locks and migration."""
import ctypes
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import uuid

ROOT=Path(__file__).resolve().parents[3]
EXE=Path(os.environ.get('JLS_TEST_EXE',ROOT/'build/jls.exe'))
q=lambda value:json.dumps(str(value),ensure_ascii=False)

class FileRuntime(unittest.TestCase):
    def setUp(self):
        self.work=ROOT/'artifacts/files'/uuid.uuid4().hex
        self.work.mkdir(parents=True)
        self.env=os.environ|{'JLS_NO_UPDATE_CHECK':'1','JLS_CONFIG_PATH':str(self.work/'config.txt'),
            'JLS_HISTORY_PATH':str(self.work/'history')}

    def execute(self,source,*,env=None,ok=True):
        script=self.work/'app.jls'
        script.write_text(source,encoding='utf8')
        result=subprocess.run([str(EXE),'--no-color','run',str(script)],cwd=self.work,
            env=self.env|(env or {}),capture_output=True,text=True,encoding='utf8',errors='replace',timeout=60)
        (self.work/'last-output.txt').write_text(result.stdout+result.stderr,encoding='utf8')
        self.assertEqual(result.returncode,0 if ok else 1,result.stdout+result.stderr)
        return result

    def test_all_47_pt_and_47_en_contracts_and_errors(self):
        result=self.execute((ROOT/'tests/e2e/runtime/files/contracts.jls').read_text(encoding='utf8'))
        self.assertIn('FILES_CONTRACTS_OK',result.stdout)
        self.assertEqual(result.stdout.count('OK FILE '),94)
        result=self.execute((ROOT/'tests/e2e/runtime/files/errors.jls').read_text(encoding='utf8'))
        self.assertIn('FILES_ERRORS_OK=293',result.stdout)

    def test_native_without_import_and_collections_composition(self):
        result=self.execute('''arquivo.criar("ação dados.txt")
arquivo.adicionarLinha("ação dados.txt"," Lucas ")
file.appendLine("ação dados.txt","JLScript")
va lines=arquivo.lerLinhas("ação dados.txt").filtrar(func(linha){return !linha.vazio()}).mapear(func(linha){retorne linha.aparar()})
mostrar(lines.juntar("|"))
mostrar(file.read("ação dados.txt").upper())
file.writeBytes("buffer.bin",[1,2,3])
mostrar(file.readBytes("buffer.bin").map(func(n){return n+1}).join(","))
mostrar(file.info("buffer.bin").tamanho)
''')
        self.assertIn('Lucas|JLScript',result.stdout)
        self.assertIn('LUCA',result.stdout)
        self.assertIn('2,3,4',result.stdout)
        self.assertEqual((self.work/'buffer.bin').read_bytes(),b'\x01\x02\x03')
        self.assertNotIn('DeprecatedModuleWarning',result.stderr)
        self.execute('arquivo.escrever(caminho="nomeado.txt",conteudo="NOMEADO")\n'
            'mostrar(file.read(path="nomeado.txt"))\n')
        self.assertEqual((self.work/'nomeado.txt').read_text(encoding='utf8'),'NOMEADO')

    def test_real_utf8_bom_utf16_and_unicode_paths(self):
        text='ação João coração 日本語 😀\r\nsegunda linha'
        folder=self.work/'pasta ação 日本語';folder.mkdir()
        fixtures={'utf8':text.encode('utf8'),'utf8-bom':b'\xef\xbb\xbf'+text.encode('utf8'),
            'utf16-le':b'\xff\xfe'+text.encode('utf-16-le'),'utf16-be':b'\xfe\xff'+text.encode('utf-16-be')}
        for name,data in fixtures.items():
            with self.subTest(encoding=name):
                path=folder/(name+' João 😀.txt');path.write_bytes(data)
                result=self.execute('import #test\ntest.equal(file.readText('+q(path)+'),'+q(text)+')\n'
                    'test.equal(file.countCharacters('+q(path)+'),'+str(len(text))+')\n'
                    'test.equal(file.isText('+q(path)+'),true)\nmostrar(file.encoding('+q(path)+'))\n')
                self.assertIn({'utf8':'utf-8','utf8-bom':'utf-8-bom','utf16-le':'utf-16-le','utf16-be':'utf-16-be'}[name],result.stdout)

    def test_lines_words_and_unicode_search_are_consistent(self):
        for delimiter in ('\n','\r\n','\r'):
            with self.subTest(delimiter=repr(delimiter)):
                text=delimiter.join(['ação','日本語','😀'])+delimiter
                path=self.work/'lines.txt';path.write_bytes(text.encode('utf8'))
                self.execute('import [#test,#json]\n'
                    'test.equal(file.countLines("lines.txt"),3)\n'
                    'test.equal(json.stringify(file.readLines("lines.txt")),"[\\"ação\\",\\"日本語\\",\\"😀\\"]")\n')
        (self.work/'words.txt').write_text('ação\u00a0日本語\t😀\nlast',encoding='utf8')
        self.execute('import #test\ntest.equal(file.countWords("words.txt"),4)\n'
            'file.write("empty.txt", "")\ntest.equal(file.countLines("empty.txt"),0)\ntest.equal(file.readLines("empty.txt").length(),0)\n'
            'file.write("overlap.txt","aaaa")\ntest.equal(file.findText("overlap.txt","aa").length(),3)\n')

    def test_atomic_replacement_preserves_encoding_and_no_temp_is_left(self):
        for encoding,bom,reported in [('utf8',b'','utf-8'),('utf8',b'\xef\xbb\xbf','utf-8-bom'),
            ('utf-16-le',b'\xff\xfe','utf-16-le'),('utf-16-be',b'\xfe\xff','utf-16-be')]:
            with self.subTest(encoding=reported):
                path=self.work/'replace.txt';path.write_bytes(bom+'ação ação'.encode(encoding))
                self.execute('import #test\ntest.equal(file.replaceText("replace.txt","ação","João"),2)\n'
                    'test.equal(file.read("replace.txt"),"João João")\ntest.equal(file.encoding("replace.txt"),'+q(reported)+')\n')
                self.assertEqual(path.read_bytes(),bom+'João João'.encode(encoding))
                self.assertFalse(list(self.work.glob('*.jls-tmp-*')))

    def test_real_binary_and_image_bytes_without_conversion(self):
        image=ROOT/'tests/assets/jlscript-vscode-real.png'
        shutil.copyfile(image,self.work/'original.png')
        # Large binary data keeps the existing #fs ByteBuffer contract. Core
        # readBytes returns a bounded native List for ordinary byte operations.
        self.execute('import #fs\nva data=fs.readBytes("original.png")\nfs.writeBytes("copied.png",data)\n'
            'mostrar(file.isBinary("copied.png"))\n')
        self.assertEqual(hashlib.sha256((self.work/'copied.png').read_bytes()).digest(),hashlib.sha256(image.read_bytes()).digest())
        self.execute('file.writeBytes("raw.bin",[0,127,128,255])\nmostrar(file.isBinary("raw.bin"))\n')
        self.assertEqual((self.work/'raw.bin').read_bytes(),bytes([0,127,128,255]))
        result=self.execute('file.read("raw.bin")',ok=False)
        self.assertIn('FileEncodingError',result.stdout+result.stderr)

    def test_limits_and_invalid_utf8_fail_without_mutation(self):
        path=self.work/'large.txt';path.write_bytes(b'A'*2048)
        for source in ('file.read("large.txt")','file.countCharacters("large.txt")'):
            result=self.execute(source,env={'JLS_FILE_MAX_READ_BYTES':'32'},ok=False)
            self.assertIn('FileSizeError',result.stdout+result.stderr)
        for data in (b'\xff',b'\xc0\x80',b'\xed\xa0\x80',b'\xe2\x82',b'\xff\xfe\x00\xd8',b'\xfe\xff\x00'):
            path.write_bytes(data)
            result=self.execute('file.read("large.txt")',ok=False)
            self.assertIn('FileEncodingError',result.stdout+result.stderr)
            self.assertEqual(path.read_bytes(),data)

    def test_legacy_alias_warns_once_and_advanced_directories_remain_real(self):
        result=self.execute('''import #file como antigo
import #file como outro
import #fs
antigo.folder.create("pasta")
fs.write("pasta/text.txt","REAL")
outro.folder.copy("pasta","copia")
fs.folder.move("copia","movida")
mostrar(antigo.read("movida/text.txt"))
mostrar(fs.folder.list("movida"))
mostrar(fs.folder.delete("movida",{recursive:true}))
''')
        self.assertEqual(result.stderr.count('DeprecatedModuleWarning'),1,result.stderr)
        self.assertIn('REAL',result.stdout)
        self.assertEqual((self.work/'pasta/text.txt').read_text(encoding='utf8'),'REAL')
        self.assertFalse((self.work/'movida').exists())
        self.execute('import #file\nfile.write("compat.txt","OK")\nmostrar(arquivo.read("compat.txt"))\n')
        self.execute('import #file como arquivo\narquivo.write("compat2.txt","OK2")\nmostrar(arquivo.read("compat2.txt"))\n')

    def test_advanced_bytebuffer_append_and_legacy_contracts(self):
        self.execute('''import [#fs,#test]
fs.write("legacy.txt", "A")
fs.append("legacy.txt", "B")
test.equal(fs.read({caminho:"legacy.txt",codificacao:"utf8"}),"AB")
va data=fs.readBytes("legacy.txt")
fs.writeBytes("legacy.bin",data)
fs.appendBytes("legacy.bin",data)
test.equal(file.readBytes("legacy.bin").length(),4)
test.equal(fs.exists("legacy.txt"),true)
test.equal(fs.size("legacy.txt"),2)
test.equal(fs.info("legacy.txt").exists,true)
fs.write("copy.txt","OLD")
fs.copy("legacy.txt","copy.txt",{overwrite:true})
test.equal(file.read("copy.txt"),"AB")
fs.move("copy.txt","moved.txt")
test.equal(fs.delete("moved.txt"),true)
fs.folder.create("exists-dir")
test.equal(fs.folder.exists("exists-dir"),true)
test.equal(fs.folder.exists("missing-dir"),false)
fs.write("serialized.txt",42)
test.equal(file.read("serialized.txt"),"42")
''')
        self.assertEqual((self.work/'legacy.bin').read_bytes(),b'ABAB')
        result=self.execute('import #fs\nfs.folder.copy("exists-dir","exists-dir/inside")',ok=False)
        self.assertIn('FilePathError',result.stdout+result.stderr)
        self.assertFalse((self.work/'exists-dir/inside').exists())


    def test_moves_across_real_volumes_when_available(self):
        with tempfile.TemporaryDirectory(prefix='jls-file-volume-') as target:
            destination=Path(target)/'moved.bin'
            if os.stat(self.work).st_dev==os.stat(target).st_dev:self.skipTest('A second physical filesystem volume is unavailable')
            source=self.work/'source.bin';contents=bytes(range(256))*256;source.write_bytes(contents)
            self.execute('mostrar(file.move("source.bin",'+q(destination)+'))')
            self.assertFalse(source.exists());self.assertEqual(destination.read_bytes(),contents)

    @unittest.skipUnless(os.name=='nt','Windows permission attributes required')
    def test_readonly_permission_error_preserves_contents(self):
        path=self.work/'readonly.txt';path.write_bytes(b'PRESERVED')
        kernel=ctypes.WinDLL('kernel32',use_last_error=True)
        kernel.SetFileAttributesW.argtypes=[ctypes.c_wchar_p,ctypes.c_uint32]
        self.assertTrue(kernel.SetFileAttributesW(str(path),1))
        try:
            result=self.execute('file.write("readonly.txt","BAD")',ok=False)
            self.assertIn('FilePermissionError',result.stdout+result.stderr)
            self.assertEqual(path.read_bytes(),b'PRESERVED')
        finally:kernel.SetFileAttributesW(str(path),128)

    @unittest.skipUnless(os.name=='nt','Windows sharing lock required')
    def test_busy_file_reports_a_controlled_busy_error(self):
        path=self.work/'busy.txt';path.write_bytes(b'LOCKED')
        kernel=ctypes.WinDLL('kernel32',use_last_error=True)
        kernel.CreateFileW.argtypes=[ctypes.c_wchar_p,ctypes.c_uint32,ctypes.c_uint32,ctypes.c_void_p,ctypes.c_uint32,ctypes.c_uint32,ctypes.c_void_p]
        kernel.CreateFileW.restype=ctypes.c_void_p
        kernel.CloseHandle.argtypes=[ctypes.c_void_p]
        handle=kernel.CreateFileW(str(path),0x80000000,0,None,3,128,None)
        self.assertNotEqual(handle,ctypes.c_void_p(-1).value)
        try:
            for source in ('file.read("busy.txt")','file.compare("busy.txt","busy.txt")'):
                result=self.execute(source,ok=False)
                self.assertIn('FileBusyError',result.stdout+result.stderr)
        finally:kernel.CloseHandle(handle)
        self.assertEqual(path.read_bytes(),b'LOCKED')

    def test_symlink_mutation_does_not_change_the_target(self):
        original=self.work/'original.txt';original.write_bytes(b'ORIGINAL')
        link=self.work/'link.txt'
        try:link.symlink_to(original)
        except OSError as error:self.skipTest('Symlink creation requires OS permission: '+str(error))
        result=self.execute('file.write("link.txt","BAD")',ok=False)
        self.assertIn('FileTypeError',result.stdout+result.stderr)
        self.assertEqual(original.read_bytes(),b'ORIGINAL');self.assertTrue(link.is_symlink())

if __name__=='__main__':unittest.main()
