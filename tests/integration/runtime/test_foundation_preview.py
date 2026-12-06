"""Real native preview lifecycle, controls and saved-source reload; no network."""
import ctypes as c
from ctypes import wintypes as w
import os
from pathlib import Path
import subprocess
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get("JLS_TEST_EXE", ROOT / "build/jls.exe"))
user = c.WinDLL("user32", use_last_error=True)
callback = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
user.EnumWindows.argtypes = [callback, w.LPARAM]
user.EnumChildWindows.argtypes = [w.HWND, callback, w.LPARAM]
user.GetWindowThreadProcessId.argtypes = [w.HWND, c.POINTER(w.DWORD)]
user.GetWindowTextW.argtypes = [w.HWND, w.LPWSTR, c.c_int]
user.GetClassNameW.argtypes = [w.HWND, w.LPWSTR, c.c_int]
user.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
user.SendMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
user.GetWindowRect.argtypes = [w.HWND, c.POINTER(w.RECT)]
user.IsWindowVisible.argtypes = [w.HWND]
user.GetDlgCtrlID.argtypes = [w.HWND]


def text(hwnd):
    value = c.create_unicode_buffer(512)
    user.GetWindowTextW(hwnd, value, len(value))
    return value.value


def windows(pid, parent=None):
    found = []
    @callback
    def visit(hwnd, _):
        owner = w.DWORD()
        user.GetWindowThreadProcessId(hwnd, c.byref(owner))
        if owner.value == pid:
            found.append(hwnd)
        return True
    if parent:
        user.EnumChildWindows(parent, visit, 0)
    else:
        user.EnumWindows(visit, 0)
    return found


class Preview(unittest.TestCase):
    def wait(self, predicate):
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            result = predicate()
            if result:
                return result
            if self.process.poll() is not None:
                self.fail(self.process.communicate()[0].decode("utf8", errors="replace"))
            time.sleep(.05)
        live = [(hex(h), text(h), bool(user.IsWindowVisible(h)), self.class_name(h)) for h in windows(self.process.pid)]
        self.fail(f"Native preview condition timed out; windows={live}")

    @staticmethod
    def class_name(hwnd):
        value = c.create_unicode_buffer(256)
        user.GetClassNameW(hwnd, value, len(value))
        return value.value

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix="jls-preview-")
        self.addCleanup(self.directory.cleanup)
        self.script = Path(self.directory.name) / "preview.jls"
        self.write("FOUNDATION_A")
        self.process = subprocess.Popen([str(EXE), "--no-color", "run", str(self.script)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
            env=os.environ | {"JLS_NO_UPDATE_CHECK": "1"})
        self.addCleanup(self.stop)
        self.host = self.wait(lambda: next((h for h in windows(self.process.pid) if text(h) == "Foundation Preview" and user.IsWindowVisible(h)), None))
        self.wait(lambda: any(text(h) == "FOUNDATION_A" for h in windows(self.process.pid, self.host)))

    def write(self, label):
        self.script.write_text('import [#ui,#style]\nva app=ui.window()\napp.title("Foundation Preview")\n'
            f'app.ui({{ text("{label}") }})\napp.open()\nmostrar("CLOSED")', encoding="utf8")

    def stop(self):
        if self.process.poll() is None:
            for hwnd in windows(self.process.pid):
                user.PostMessageW(hwnd, 0x10, 0, 0)
            try:
                self.process.wait(timeout=4)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait(timeout=4)
        self.process.stdout.close()

    def test_saved_file_f5_updates_actual_native_text(self):
        self.write("FOUNDATION_B")
        user.PostMessageW(self.host, 0x100, 0x74, 0)  # F5 to the actual event loop
        def updated():
            for host in windows(self.process.pid):
                labels = [text(h) for h in windows(self.process.pid, host)]
                if "FOUNDATION_B" in labels and "FOUNDATION_A" not in labels:
                    return host
        host = self.wait(updated)
        user.PostMessageW(host, 0x10, 0, 0)
        output = self.process.communicate(timeout=8)[0].decode("utf8")
        self.assertEqual(self.process.returncode, 0, output)
        self.assertIn("CLOSED", output)

    def test_drawer_visible_inside_host_and_compact(self):
        trigger = next(h for h in windows(self.process.pid, self.host) if text(h) == "Opções de preview")
        self.assertTrue(user.IsWindowVisible(trigger))
        user.SendMessageW(self.host, 0x0111, user.GetDlgCtrlID(trigger), trigger)  # WM_COMMAND / BN_CLICKED
        panel = self.wait(lambda: next((h for h in windows(self.process.pid) if text(h) == "Preview JLScript" and user.IsWindowVisible(h)), None))
        outer, drawer = w.RECT(), w.RECT()
        user.GetWindowRect(self.host, c.byref(outer))
        user.GetWindowRect(panel, c.byref(drawer))
        self.assertLessEqual(drawer.right - drawer.left, (outer.right - outer.left) * .36)
        self.assertGreaterEqual(drawer.left, outer.left)
        self.assertLessEqual(drawer.right, outer.right)
        labels = [text(h) for h in windows(self.process.pid, panel) if user.IsWindowVisible(h)]
        self.assertIn("Mostrar área segura genérica", labels)
        self.assertNotIn("Mais opções", labels)


if __name__ == "__main__":
    unittest.main(verbosity=2)
