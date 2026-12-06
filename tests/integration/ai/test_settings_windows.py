"""Existing native settings menu remains usable after bot settings removal."""
import os
import json
from pathlib import Path
import subprocess
import sys
import unittest
ROOT=Path(__file__).resolve().parents[3]
sys.path[:0]=[str(ROOT),str(ROOT/"tests/integration/packages")]
import test_packages as packages
from test_confirmation_windows import PtyProcess


@unittest.skipUnless(os.name=="nt","Windows ConPTY")
class SettingsConsole(unittest.TestCase):
    def setUp(self):
        self.fixture=packages.Packages(methodName="runTest");self.fixture.setUp()
        self.fixture.env["JLS_AI_PATH"]=str(ROOT/"JLS_AI/main.py")
    def tearDown(self):self.fixture.tearDown()
    def test_native_configuration_menu_opens_and_closes(self):
        with PtyProcess([str(packages.JLS),"config"],self.fixture) as child:
            child.expect("JLS AI");child.send("\x1b");self.assertEqual(child.finish(),0)
    def test_status_and_config_do_not_require_a_model_response(self):
        for args in [["ai","status"],["ai","config"]]:
            result=subprocess.run([str(packages.JLS),*args],env=self.fixture.env,cwd=self.fixture.project,capture_output=True,encoding="utf-8",timeout=15)
            self.assertEqual(result.returncode,0,result.stderr)
            document=json.loads(result.stdout)
            self.assertEqual(document["provider"],"provider-chain" if args[-1]=="status" else "ollama-cloud")
            if args[-1]=="status":
                self.assertEqual(document["connection"],"not_tested")
                self.assertEqual(document["roles"],["chat","code","agent"])


if __name__=="__main__":unittest.main()
