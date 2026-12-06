"""Every official example is parsed by the real frontend, with no execution I/O."""
import os
from pathlib import Path
import re
import subprocess
import unittest

ROOT=Path(__file__).resolve().parents[3]
EXE=Path(os.environ.get('JLS_TEST_EXE',ROOT/'build/jls.exe'))

class Examples(unittest.TestCase):
    def test_all_official_examples_parse_without_retired_modules(self):
        files=[p for p in (ROOT/'examples').rglob('*.jls') if not any(x in ('build','artifacts','.jls-cache') for x in p.parts)]
        self.assertTrue(files)
        for path in sorted(files):
            with self.subTest(example=str(path.relative_to(ROOT))):
                text=path.read_text(encoding='utf8')
                self.assertIsNone(re.search(r'#(?:image|audio)\b',text))
                result=subprocess.run([str(EXE),'--no-color','lint',str(path)],capture_output=True,
                    text=True,encoding='utf8',timeout=20,env=os.environ|{'JLS_NO_UPDATE_CHECK':'1'})
                self.assertEqual(result.returncode,0,result.stdout+result.stderr)
        print('Official examples parsed:',len(files))

if __name__=='__main__':unittest.main(verbosity=2)
