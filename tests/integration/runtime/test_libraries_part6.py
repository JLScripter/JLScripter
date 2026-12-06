"""Part 6: real CLI, native crypto, physical CSV/XML/archives in isolated directories."""
import base64
import csv
import gzip
import hashlib
import hmac
import io
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tarfile
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get("JLS_TEST_EXE", ROOT / "build/jls.exe"))
Q = lambda text: json.dumps(str(text), ensure_ascii=False)
KEY = base64.b64encode(bytes(32)).decode()  # Public test vector, never a user's credential.

class Part6(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="jls-part6-")
        self.addCleanup(self.temp.cleanup)
        self.work = Path(self.temp.name)

    def run_jls(self, code, ok=True):
        script = self.work / "case.jls"
        script.write_text(code, encoding="utf8")
        p = subprocess.run([str(EXE), "--no-color", "run", str(script)], cwd=self.work,
            env=os.environ | {"JLS_NO_UPDATE_CHECK":"1", "JLS_CONFIG_PATH":str(self.work / "config")},
            text=True, encoding="utf8", capture_output=True, timeout=40)
        self.assertEqual(p.returncode, 0 if ok else 1, p.stdout + p.stderr)
        if not ok:
            self.assertNotIn("JL010", p.stdout + p.stderr)
        return p.stdout if ok else p.stdout + p.stderr

    def write(self, name, data):
        path = self.work / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data if isinstance(data, bytes) else data.encode("utf8"))
        return path

    def zip(self, entries, name="data.zip"):
        path = self.work / name
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
            for name, data in entries: z.writestr(name, data)
        return path

    def extract(self, path, dest=None, options="", ok=True):
        return self.run_jls(f'import #compress\ncompress.extract({Q(path)}, {Q(dest or self.work / "out")}{", " + options if options else ""})', ok)

    def test_crypto_hash_and_hmac_vectors(self):
        out = self.run_jls('import #crypto\nmostrar(crypto.sha1("abc"))\nmostrar(crypto.sha256("abc"))\nmostrar(crypto.sha512("abc"))\nmostrar(crypto.hmac.sha256("The quick brown fox jumps over the lazy dog", "key"))')
        self.assertEqual(out.splitlines(), [hashlib.sha1(b"abc").hexdigest(), hashlib.sha256(b"abc").hexdigest(), hashlib.sha512(b"abc").hexdigest(), hmac.new(b"key", b"The quick brown fox jumps over the lazy dog", hashlib.sha256).hexdigest()])

    def test_crypto_uuid_and_random_format(self):
        out = self.run_jls('import #crypto\nmostrar(crypto.uuid())\nmostrar(crypto.random(32))\nmostrar(crypto.random(32))\nmostrar(crypto.random(0))').splitlines()
        self.assertRegex(out[0], r'^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$')
        self.assertEqual(len(base64.b64decode(out[1], validate=True)), 32)
        self.assertNotEqual(out[1], out[2])

    def test_crypto_base64_strict(self):
        self.assertEqual(self.run_jls('import #crypto\nmostrar(crypto.base64.decode(crypto.base64.encode("Olá 😀")))').strip(), "Olá 😀")
        for bad in ("?", "A===", "AB==", "AA=", "====", "AA==extra"):
            with self.subTest(bad=bad): self.run_jls(f'import #crypto\ncrypto.base64.decode({Q(bad)})', False)

    def aes(self, text):
        return self.run_jls(f'import #crypto\nmostrar(crypto.aes.encrypt({Q(text)}, {Q(KEY)}))').strip()

    def test_crypto_new_aes_unicode_empty_and_large(self):
        for text in ("", "Olá 😀\0texto", "A" * (2*1024*1024+17)):
            # A large real fixture is read by the language rather than by its source parser.
            file = self.write("message.txt", text)
            code = f'import [#crypto, #fs]\nva text=fs.readText({Q(file)})\nva packet=crypto.aes.encrypt(text,{Q(KEY)})\nmostrar(crypto.aes.decrypt(packet,{Q(KEY)}) == text)'
            if "\0" in text:
                packet = self.aes(text)
                self.assertTrue(packet.startswith("JLS-AES:1:A256GCM:12:16:"))
                self.assertEqual(self.run_jls(f'import #crypto\nmostrar(crypto.aes.decrypt({Q(packet)}, {Q(KEY)}) == {Q(text)})').strip(), "true")
            else: self.assertEqual(self.run_jls(code).strip(), "true")

    def test_crypto_legacy_nist_empty_packet(self):
        packet = base64.b64encode(bytes(12) + bytes.fromhex("530f8afbc74536b9a963b4f1c4cb738b")).decode()
        self.assertEqual(self.run_jls(f'import #crypto\nmostrar(crypto.aes.decrypt({Q(packet)}, {Q(KEY)}) == "")').strip(), "true")

    def test_crypto_aes_tampering_and_wrong_keys(self):
        packet = self.aes("SYNTHETIC-PLAINTEXT")
        header, payload = packet.rsplit(":", 1)
        raw = bytearray(base64.b64decode(payload))
        bad_packets = ["JLS-AES:2:" + payload, header+":"+base64.b64encode(raw[:20]).decode()]
        for index in (0, 12, len(raw)-1):
            changed = raw.copy(); changed[index] ^= 1
            bad_packets.append(header+":"+base64.b64encode(changed).decode())
        bad_packets.append(payload)  # Stripping authenticated header must fail.
        for bad in bad_packets:
            with self.subTest(length=len(bad)):
                output=self.run_jls(f'import #crypto\nmostrar(crypto.aes.decrypt({Q(bad)}, {Q(KEY)}))', False)
                self.assertNotIn("SYNTHETIC-PLAINTEXT", output.split("Mensagem:")[-1])
        self.run_jls(f'import #crypto\ncrypto.aes.decrypt({Q(packet)}, {Q(base64.b64encode(bytes([1])*32).decode())})', False)
        self.run_jls('import #crypto\ncrypto.aes.encrypt("data","invalid")', False)

    def test_crypto_password_hash_salt_costs_aliases(self):
        out = self.run_jls('''import #crypto
va a=crypto.password.hash("synthetic", {memoryKiB:19456, iterations:2})
va b=crypto.senha.criar("synthetic", {memoriaKiB:19456, iteracoes:2})
mostrar(a != b)
mostrar(crypto.password.verify("synthetic",a))
mostrar(crypto.senha.verificar("incorrect",a))
''')
        self.assertEqual(out.splitlines(), ["true", "true", "false"])
        self.run_jls('import #crypto\ncrypto.password.hash("synthetic",{memoryKiB:999999999})', False)
        self.run_jls('import #crypto\ncrypto.password.verify("synthetic","$jls$1$argon2id$999999999$2$1$a$b")', False)

    def test_crypto_scrypt_fallback(self):
        self.assertEqual(self.run_jls('import #crypto\nva hash=crypto.password.hash("synthetic",{algorithm:"scrypt"})\nmostrar(crypto.password.verify("synthetic",hash))').strip(), "true")

    def test_compress_roundtrip_unicode_empty_files_directories(self):
        source=self.work / "origem"; (source / "vazio").mkdir(parents=True)
        self.write("origem/ação😀/file.txt", "conteúdo"); self.write("origem/empty.txt", b"")
        archive=self.work / "ação.zip";dest=self.work / "resultado"
        self.run_jls(f'import #compress\ncompress.create({Q(source)},{Q(archive)})\ncompress.extract({Q(archive)},{Q(dest)})')
        self.assertEqual((dest / "ação😀/file.txt").read_text(encoding="utf8"), "conteúdo")
        self.assertEqual((dest / "empty.txt").stat().st_size, 0);self.assertTrue((dest / "vazio").is_dir())
        with zipfile.ZipFile(archive) as z: self.assertIsNone(z.testzip())

    def test_compress_zip_slip_portable_separators(self):
        for name in ("../escape", "a/../../escape", "..\\escape", "/absolute", "C:/drive", "\\\\host\\share", "dir/../../escape", "file.txt:ads"):
            with self.subTest(name=name):
                archive=self.zip([(name,b"BAD")]);self.extract(archive,ok=False)
                self.assertFalse((self.work / "out").exists())
        self.assertFalse((self.work / "escape").exists())

    def test_compress_zip_symlink_and_tar_hardlink(self):
        path=self.work / "link.zip"
        with zipfile.ZipFile(path,"w") as z:
            info=zipfile.ZipInfo("link");info.create_system=3;info.external_attr=(0o120777 <<16);z.writestr(info,"../escape")
        self.assertRegex(self.extract(path,ok=False), "link|inseguro")
        path=self.work / "link.tar"
        with tarfile.open(path,"w") as tar:
            info=tarfile.TarInfo("hard");info.type=tarfile.LNKTYPE;info.linkname="../escape";tar.addfile(info)
        self.assertRegex(self.extract(path,ok=False), "link|inseguro")

    def test_compress_preexisting_junction(self):
        destination=self.work / "out";destination.mkdir();outside=self.work / "outside";outside.mkdir()
        link=destination / "redirect"
        if os.name=="nt":
            command=f'cmd.exe /D /S /C "mklink /J "{link}" "{outside}""'
            result=subprocess.run(command,capture_output=True)
            self.assertEqual(result.returncode,0,result.stderr)
        else: link.symlink_to(outside,target_is_directory=True)
        archive=self.zip([("redirect/victim",b"BAD")]);self.extract(archive,destination,ok=False)
        self.assertFalse((outside / "victim").exists())

    def test_compress_no_silent_overwrite_and_explicit_replacement(self):
        dest=self.work / "out";dest.mkdir();self.write("out/keep.txt", "KEEP")
        archive=self.zip([("new.txt", b"NEW"), ("keep.txt",b"REPLACED")])
        self.extract(archive,dest,ok=False)
        self.assertEqual((dest / "keep.txt").read_bytes(), b"KEEP");self.assertFalse((dest / "new.txt").exists())
        self.extract(archive,dest,"{sobrescrever:true}")
        self.assertEqual((dest / "keep.txt").read_bytes(),b"REPLACED")
        self.assertEqual((dest / "new.txt").read_bytes(),b"NEW")

    def test_compress_existing_hardlink_cannot_modify_external_inode(self):
        dest=self.work / "out";dest.mkdir();outside=self.write("outside.txt", "SAFE")
        os.link(outside,dest / "victim")
        archive=self.zip([("victim",b"REPLACED")]);self.extract(archive,dest,ok=False)
        self.assertEqual(outside.read_bytes(),b"SAFE")
        self.extract(archive,dest,"{overwrite:true}")
        self.assertEqual(outside.read_bytes(),b"SAFE");self.assertEqual((dest / "victim").read_bytes(),b"REPLACED")

    @unittest.skipUnless(os.name=="nt", "Windows sharing-mode rollback fixture")
    def test_compress_rollback_after_commit_write_failure(self):
        import ctypes
        from ctypes import wintypes
        dest=self.work / "out";dest.mkdir()
        first=self.write("out/first.txt",b"ORIGINAL")
        locked=self.write("out/locked.txt",b"LOCKED")
        archive=self.zip([("first.txt",b"NEW"),("created.txt",b"CREATED"),("locked.txt",b"BAD")])
        kernel=ctypes.WinDLL("kernel32",use_last_error=True)
        kernel.CreateFileW.argtypes=[wintypes.LPCWSTR,wintypes.DWORD,wintypes.DWORD,ctypes.c_void_p,wintypes.DWORD,wintypes.DWORD,wintypes.HANDLE]
        kernel.CreateFileW.restype=wintypes.HANDLE
        kernel.CloseHandle.argtypes=[wintypes.HANDLE]
        handle=kernel.CreateFileW(str(locked),0x80000000,3,None,3,0,None)
        self.assertNotEqual(handle,ctypes.c_void_p(-1).value)
        try: self.extract(archive,dest,"{overwrite:true}",ok=False)
        finally: kernel.CloseHandle(handle)
        self.assertEqual(first.read_bytes(),b"ORIGINAL")
        self.assertEqual(locked.read_bytes(),b"LOCKED")
        self.assertFalse((dest / "created.txt").exists())
        self.assertEqual(list(self.work.glob(".jls-archive-*")),[])

    def test_compress_truncation_crc_and_partial_cleanup(self):
        archive=self.zip([("first.txt",b"FIRST"),("bad.txt",b"SECOND")]);raw=archive.read_bytes()
        for changed in (raw[:-15], raw[:20]):
            archive.write_bytes(changed);self.extract(archive,ok=False);self.assertFalse((self.work / "out").exists())
        archive.write_bytes(raw)
        with zipfile.ZipFile(archive) as z: item=z.getinfo("bad.txt")
        offset=item.header_offset;name_len,extra_len=struct.unpack_from("<HH",raw,offset+26)
        changed=bytearray(raw);changed[offset+30+name_len+extra_len] ^= 0x20;archive.write_bytes(changed)
        self.extract(archive,ok=False);self.assertFalse((self.work / "out").exists())
        self.assertEqual(list(self.work.glob(".jls-archive-*")),[])

    def test_compress_limits_during_processing(self):
        archive=self.zip([("a/b/c.txt",b"A"*50000),("d.txt",b"B"*100)])
        for options in ("{maxEntries:1}","{maxFileBytes:1000}","{maxBytes:1000}","{maxDepth:2}","{maxRatio:2}","{maxArchiveBytes:10}"):
            with self.subTest(options=options):
                self.extract(archive,options=options,ok=False);self.assertFalse((self.work / "out").exists())
        self.assertEqual(list(self.work.glob(".jls-archive-*")),[])

    def test_compress_duplicate_paths_and_write_failure(self):
        archive=self.zip([("a/../x",b"BAD")]);self.extract(archive,ok=False)
        archive=self.zip([("same",b"a"),("same",b"b")]);self.extract(archive,ok=False)
        bad=self.write("not-directory",b"KEEP")
        self.extract(archive,bad / "out",ok=False);self.assertEqual(bad.read_bytes(),b"KEEP")

    def test_compress_gzip_crc_length_trailing_and_concatenated(self):
        valid=gzip.compress(b"ORIGINAL",mtime=0)
        for changed in (valid[:-1], valid[:-8], valid + b"garbage", valid[:10]+b"garbage", valid[:-8]+bytes([valid[-8]^1])+valid[-7:]):
            file=self.write("bad.gz",changed)
            self.run_jls(f'import [#compress,#fs]\ncompress.gunzipBytes(fs.readBytes({Q(file)}))',False)
        file=self.write("concat.gz",valid+gzip.compress(b"SECOND",mtime=0))
        self.assertEqual(self.run_jls(f'import [#compress,#fs]\nmostrar(compress.gunzipBytes(fs.readBytes({Q(file)})).toString("utf-8"))').strip(),"ORIGINALSECOND")

    def test_compress_gzip_files_empty_and_no_overwrite(self):
        source=self.write("empty",b"")
        self.run_jls(f'import #compress\nva zipped=compress.gzip({Q(source)})\ncompress.gunzip(zipped,{Q(self.work / "restored")})')
        self.assertEqual((self.work / "restored").read_bytes(),b"")
        self.run_jls(f'import #compress\ncompress.gzip({Q(source)})',False)
        self.run_jls(f'import #compress\ncompress.gzip({Q(source)},{Q(self.work / "empty.gz")},{{overwrite:true}})')

    def test_compress_gzip_file_corruption_preserves_destination(self):
        data=bytearray(gzip.compress(b"BAD",mtime=0));data[-8]^=1
        file=self.write("bad.gz",bytes(data));target=self.write("keep.txt",b"KEEP")
        self.run_jls(f'import #compress\ncompress.gunzip({Q(file)},{Q(target)},{{overwrite:true}})',False)
        self.assertEqual(target.read_bytes(),b"KEEP")

    def test_compress_list_verifies_integrity_and_limits(self):
        file=self.zip([("a",b"A"),("b",b"B")])
        self.run_jls(f'import #compress\ncompress.list({Q(file)},{{maxEntries:1}})',False)
        file.write_bytes(file.read_bytes()[:-10])
        self.run_jls(f'import #compress\ncompress.list({Q(file)})',False)

    def test_compress_legacy_zero_padded_zip_is_readable(self):
        file=self.zip([("file.txt",b"PRESERVED")])
        raw=file.read_bytes();file.write_bytes(raw+b"\0"*(10240-len(raw)))
        self.extract(file)
        self.assertEqual((self.work / "out/file.txt").read_bytes(),b"PRESERVED")

    def test_compress_source_depth_and_output_inside_source_rejected(self):
        source=self.work / "source"; (source / "a/b/c").mkdir(parents=True)
        self.write("source/a/b/c/file",b"SAFE")
        self.run_jls(f'import #compress\ncompress.create({Q(source)},{Q(source / "self.zip")})',False)
        self.run_jls(f'import #compress\ncompress.create({Q(source)},{Q(self.work / "deep.zip")},{{maxDepth:2}})',False)
        self.assertFalse((self.work / "deep.zip").exists())
        self.assertFalse((source / "self.zip").exists())

    def test_compress_invalid_archive_not_raw_passthrough(self):
        file=self.write("fake.zip",b"not an archive")
        self.run_jls(f'import #compress\ncompress.list({Q(file)})',False)
        self.extract(file,ok=False)

    def test_csv_empty_and_default_strings(self):
        file=self.write("empty.csv",b"")
        self.assertEqual(self.run_jls(f'import #csv\nmostrar(csv.read({Q(file)}))').strip(),"[]")
        file=self.write("data.csv","code,number,empty\n00123,20,\n")
        data=json.loads(self.run_jls(f'import #csv\nmostrar(csv.read({Q(file)}))'))
        self.assertEqual(data,[{"code":"00123","number":"20","empty":""}])

    def test_csv_quotes_newline_bom_unicode_and_eof(self):
        text='\ufeffname;quote;lines\r\n"ação 😀";"a""b";"first\r\nsecond"'
        file=self.write("data.csv",text)
        data=json.loads(self.run_jls(f'import #csv\nmostrar(csv.ler({Q(file)},{{separador:";"}}))'))
        self.assertEqual(data,[{"name":"ação 😀","quote":'a"b',"lines":"first\r\nsecond"}])

    def test_csv_invalid_headers_rows_and_quotes(self):
        for text in (",name\n1,x", " ,name\n1,x", "name,name\nx,y", "a,b\n1", 'a\n"not closed', 'a\n"closed"bad', 'a\nbad"quote'):
            with self.subTest(text=text):
                file=self.write("bad.csv",text)
                out=self.run_jls(f'import #csv\ncsv.read({Q(file)})',False)
                self.assertIn("Linha:",out);self.assertIn("Coluna:",out)

    def test_csv_type_conversion_preserves_identifiers_and_precision(self):
        file=self.write("data.csv","code,n,bool,big\n00123,12.5,true,9007199254740993")
        data=json.loads(self.run_jls(f'import #csv\nmostrar(csv.read({Q(file)},{{convertTypes:true}}))'))
        self.assertEqual(data,[{"code":"00123","n":12.5,"bool":True,"big":"9007199254740993"}])

    def test_csv_columns_required_limits_and_invalid_encoding(self):
        file=self.write("data.csv","a,b,c\n1,2,3\n4,,6")
        self.assertEqual(json.loads(self.run_jls(f'import #csv\nmostrar(csv.read({Q(file)},{{colunas:["c","a"]}}))')),[{"c":"3","a":"1"},{"c":"6","a":"4"}])
        for opts in ('{required:["b"]}', '{maxRecords:1}', '{maxColumns:2}', '{columns:["missing"]}'):
            self.run_jls(f'import #csv\ncsv.read({Q(file)},{opts})',False)
        file=self.write("invalid.csv",b'a\n\xff')
        self.run_jls(f'import #csv\ncsv.read({Q(file)})',False)

    def test_csv_export_order_roundtrip_and_formula_opt_in(self):
        file=self.work / "output.csv"
        self.run_jls(f'import #csv\ncsv.write({Q(file)},[{{a:"=1+1",b:"Olá, mundo"}}],{{columns:["b","a"]}})')
        with file.open(encoding="utf8",newline="") as stream: self.assertEqual(list(csv.reader(stream)),[["b","a"],["Olá, mundo","=1+1"]])
        self.run_jls(f'import #csv\ncsv.write({Q(file)},[{{a:"=1+1",b:"@cmd"}}],{{protegerFormulas:true}})')
        with file.open(encoding="utf8",newline="") as stream: self.assertEqual(list(csv.reader(stream))[1],["'=1+1","'@cmd"])
        data=json.loads(self.run_jls(f'import #csv\nmostrar(csv.read({Q(file)}))'))
        self.assertEqual(data[0]["a"],"'=1+1")

    def test_csv_atomic_validation_preserves_existing_file(self):
        file=self.write("keep.csv",b"KEEP")
        for rows in ('[{a:1},{b:2}]','[{a:1},{a:2,b:3}]','[{a:1},{a:{x:2}}]'):
            self.run_jls(f'import #csv\ncsv.write({Q(file)},{rows})',False);self.assertEqual(file.read_bytes(),b"KEEP")

    def test_xml_default_attributes_repeats_unicode_namespaces(self):
        text='<r xmlns:n="urn:test"><n:ação a="&quot;">Olá 😀</n:ação><item>1</item><item>2</item><empty/></r>'
        data=json.loads(self.run_jls(f'import #xml\nmostrar(xml.parse({Q(text)}))'))
        self.assertEqual(data["r"]["@atributos"]["xmlns:n"],"urn:test")
        self.assertEqual(data["r"]["n:ação"]["#texto"],"Olá 😀")
        self.assertEqual(data["r"]["item"],["1","2"])

    def test_xml_mixed_content_ordered_roundtrip(self):
        source='<?xml version="1.0"?>\n<!--before--><r a="x">A<b>B</b>C<![CDATA[<raw>]]><i/><?target data?>D</r><!--after-->'
        out=self.run_jls(f'import #xml\nva opts={{preservarOrdem:true}}\nva tree=xml.parse({Q(source)},opts)\nva serialized=xml.create(tree,opts)\nmostrar(tree)\nmostrar(xml.parse(serialized,opts))\nmostrar(serialized)')
        lines=out.splitlines()
        self.assertEqual(json.loads(lines[0]),json.loads(lines[1]))
        self.assertIn('A<b>B</b>C<![CDATA[<raw>]]><i></i><?target data?>D',out)
        self.assertIn("<!--before-->",out);self.assertIn("<!--after-->",out)

    def test_xml_doctype_inside_cdata_and_comment_is_data(self):
        source='<r><![CDATA[<!DOCTYPE fake>]]><!-- <!ENTITY nope> --></r>'
        self.assertEqual(json.loads(self.run_jls(f'import #xml\nmostrar(xml.parse({Q(source)}))')),{"r":"<!DOCTYPE fake>"})

    def test_xml_dtd_xxe_unknown_entities_are_rejected(self):
        for source in ('<!DOCTYPE r SYSTEM "file:///sensitive"><r/>','<!DOCTYPE r [<!ENTITY x "expanded">]><r>&x;</r>','<r>&unknown;</r>','<r><!ENTITY x "bad"></r>'):
            with self.subTest(source=source): self.run_jls(f'import #xml\nxml.parse({Q(source)})',False)

    def test_xml_strict_malformed_documents(self):
        for source in ('<r a="1"b="2"/>','<r a="1" a="2"/>','<r><x></r>','<r/>text','<r/><s/>','<r>','<r><!--bad--comment--></r>','<r>]]></r>','<r a="<"/>','<r>&#0;</r>','<r>&#xD800;</r>','<r>&#x110000;</r>'):
            with self.subTest(source=source): self.run_jls(f'import #xml\nxml.parse({Q(source)})',False)

    def test_xml_limits_depth_nodes_and_input(self):
        for source, opts in (("<a>"*129+"</a>"*129,"{}"),("<r><a/><b/></r>","{maxNodes:2}"),("<r><a/></r>","{maxDepth:1}")):
            self.run_jls(f'import #xml\nxml.parse({Q(source)},{opts})',False)
        file=self.write("huge.xml",b"<r>"+b"A"*(8*1024*1024)+b"</r>")
        self.run_jls(f'import #xml\nxml.read({Q(file)})',False)

    def test_xml_escaping_normalization_and_xml_space(self):
        source='<r a="x\ny&#10;z">&#65;&#x1F600;\r\nZ</r>'
        data=json.loads(self.run_jls(f'import #xml\nmostrar(xml.parse({Q(source)}))'))
        self.assertEqual(data["r"]["@atributos"]["a"],"x y\nz");self.assertEqual(data["r"]["#texto"],"A😀\nZ")
        source='<r xml:space="preserve">  spaced  </r>'
        self.assertEqual(json.loads(self.run_jls(f'import #xml\nmostrar(xml.parse({Q(source)}))'))["r"]["#texto"],"  spaced  ")

    def test_xml_file_location_uses_official_diagnostic(self):
        file=self.write("config.xml","<r>\n  <x>\n</r>")
        out=self.run_jls(f'import #xml\nxml.read({Q(file)})',False)
        self.assertIn(str(file),out);self.assertIn("Linha: 3",out);self.assertIn("Coluna:",out)
        self.assertNotIn("Trecho:",out)

    def test_xml_caught_errors_include_data_location(self):
        out=self.run_jls('import #xml\ntry { xml.parse("<r>\\n<x></r>") } catch(e) { mostrar(e.line); mostrar(e.column); mostrar(e.file) }')
        self.assertEqual(out.splitlines()[0],"2")
        self.assertEqual(out.splitlines()[-1],"<xml.parse>")

    def test_xml_ordered_max_depth_includes_elements_only(self):
        self.assertEqual(self.run_jls('import #xml\nva opts={preserveOrder:true,maxDepth:1}\nva tree=xml.parse("<r>text</r>",opts)\nmostrar(xml.create(tree,opts))').strip(),"<r>text</r>")

    def test_xml_save_validates_before_replacing(self):
        file=self.write("keep.xml",b"<keep/>")
        self.run_jls(f'import #xml\nxml.save({Q(file)},"<r>")',False);self.assertEqual(file.read_bytes(),b"<keep/>")
        self.run_jls(f'import #xml\nxml.save({Q(file)},{{root:{{item:"ação & <x>"}}}})')
        self.assertEqual(json.loads(self.run_jls(f'import #xml\nmostrar(xml.read({Q(file)}))')),{"root":{"item":"ação & <x>"}})

if __name__=="__main__": unittest.main(verbosity=2)
