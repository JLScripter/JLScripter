"""Real Windows ConPTY confirmations: Enter is CR, not piped LF.

No external dependency or visible window. Only test-owned child processes are
terminated on timeout; output and project evidence remain under artifacts/.
"""
import ctypes
from ctypes import wintypes as wt
import json
import os
from pathlib import Path
import subprocess
import threading
import time
import unittest

import test_packages as packages


if os.name == "nt":
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)

    class Coord(ctypes.Structure):
        _fields_ = [("x", wt.SHORT), ("y", wt.SHORT)]

    class StartupInfo(ctypes.Structure):
        _fields_ = [("cb", wt.DWORD), ("reserved", wt.LPWSTR),
                    ("desktop", wt.LPWSTR), ("title", wt.LPWSTR),
                    ("x", wt.DWORD), ("y", wt.DWORD), ("cx", wt.DWORD),
                    ("cy", wt.DWORD), ("chars_x", wt.DWORD), ("chars_y", wt.DWORD),
                    ("fill", wt.DWORD), ("flags", wt.DWORD), ("show", wt.WORD),
                    ("reserved_size", wt.WORD), ("reserved_bytes", wt.LPVOID),
                    ("stdin", wt.HANDLE), ("stdout", wt.HANDLE), ("stderr", wt.HANDLE)]

    class StartupInfoEx(ctypes.Structure):
        _fields_ = [("info", StartupInfo), ("attributes", wt.LPVOID)]

    class ProcessInfo(ctypes.Structure):
        _fields_ = [("process", wt.HANDLE), ("thread", wt.HANDLE),
                    ("pid", wt.DWORD), ("tid", wt.DWORD)]

    kernel.CreatePipe.argtypes = [ctypes.POINTER(wt.HANDLE), ctypes.POINTER(wt.HANDLE), wt.LPVOID, wt.DWORD]
    kernel.CreatePseudoConsole.argtypes = [Coord, wt.HANDLE, wt.HANDLE, wt.DWORD, ctypes.POINTER(wt.HANDLE)]
    kernel.CreatePseudoConsole.restype = ctypes.c_long
    kernel.ClosePseudoConsole.argtypes = [wt.HANDLE]
    kernel.ClosePseudoConsole.restype = None
    kernel.InitializeProcThreadAttributeList.argtypes = [wt.LPVOID, wt.DWORD, wt.DWORD, ctypes.POINTER(ctypes.c_size_t)]
    kernel.UpdateProcThreadAttribute.argtypes = [wt.LPVOID, wt.DWORD, ctypes.c_size_t, wt.LPVOID, ctypes.c_size_t, wt.LPVOID, wt.LPVOID]
    kernel.DeleteProcThreadAttributeList.argtypes = [wt.LPVOID]
    kernel.CreateProcessW.argtypes = [wt.LPCWSTR, wt.LPWSTR, wt.LPVOID, wt.LPVOID, wt.BOOL, wt.DWORD, wt.LPVOID, wt.LPCWSTR, wt.LPVOID, ctypes.POINTER(ProcessInfo)]
    kernel.ReadFile.argtypes = [wt.HANDLE, wt.LPVOID, wt.DWORD, ctypes.POINTER(wt.DWORD), wt.LPVOID]
    kernel.WriteFile.argtypes = kernel.ReadFile.argtypes
    kernel.WaitForSingleObject.argtypes = [wt.HANDLE, wt.DWORD]
    kernel.WaitForSingleObject.restype = wt.DWORD
    kernel.GetExitCodeProcess.argtypes = [wt.HANDLE, ctypes.POINTER(wt.DWORD)]
    kernel.TerminateProcess.argtypes = [wt.HANDLE, wt.UINT]
    kernel.CloseHandle.argtypes = [wt.HANDLE]
    kernel.GetStdHandle.argtypes = [wt.DWORD]
    kernel.GetStdHandle.restype = wt.HANDLE
    kernel.SetStdHandle.argtypes = [wt.DWORD, wt.HANDLE]


class PtyProcess:
    def __init__(self, command, fixture):
        self.fixture = fixture
        self.console = wt.HANDLE()
        self.process = ProcessInfo()
        self.attributes = None
        self.attributes_initialized = False
        self.handles = []
        self.chunks = []
        self.reader = None
        try:
            read_in, self.write_in = self.pipe()
            self.read_out, write_out = self.pipe()
            result = kernel.CreatePseudoConsole(Coord(160, 32), read_in, write_out, 0, ctypes.byref(self.console))
            if result < 0:
                raise OSError(f"CreatePseudoConsole failed: 0x{result & 0xffffffff:08x}")
            self.reader = threading.Thread(target=self.read, daemon=True)
            self.reader.start()
            size = ctypes.c_size_t()
            kernel.InitializeProcThreadAttributeList(None, 1, 0, ctypes.byref(size))
            self.attributes = ctypes.create_string_buffer(size.value)
            self.check(kernel.InitializeProcThreadAttributeList(self.attributes, 1, 0, ctypes.byref(size)))
            self.attributes_initialized = True
            self.check(kernel.UpdateProcThreadAttribute(self.attributes, 0, 0x20016,
                       self.console, ctypes.sizeof(wt.HANDLE), None, None))
            startup = StartupInfoEx()
            startup.info.cb = ctypes.sizeof(startup)
            startup.attributes = ctypes.cast(self.attributes, wt.LPVOID)
            environment = fixture.env | {"JLS_PACKAGE_REGISTRY": str(fixture.index)}
            env_block = ctypes.create_unicode_buffer("\0".join(f"{key}={value}" for key, value in sorted(environment.items(), key=lambda item: item[0].upper())) + "\0\0")
            command_line = ctypes.create_unicode_buffer(subprocess.list2cmdline(command))
            # A CTest/Python host has redirected standard handles. Do not copy
            # those into the ConPTY child; let its console supply the handles.
            saved = [(stream, kernel.GetStdHandle(stream)) for stream in (-10, -11, -12)]
            try:
                for stream, unused in saved:
                    self.check(kernel.SetStdHandle(stream, None))
                self.check(kernel.CreateProcessW(None, command_line, None, None, False,
                           0x80000 | 0x400, env_block, str(fixture.project), ctypes.byref(startup), ctypes.byref(self.process)))
            finally:
                for stream, handle in saved:
                    kernel.SetStdHandle(stream, handle)
            for handle in (read_in, write_out):
                kernel.CloseHandle(handle)
                self.handles.remove(handle)
        except BaseException:
            self.close()
            raise

    @staticmethod
    def check(ok):
        if not ok:
            raise ctypes.WinError(ctypes.get_last_error())

    def pipe(self):
        read, write = wt.HANDLE(), wt.HANDLE()
        self.check(kernel.CreatePipe(ctypes.byref(read), ctypes.byref(write), None, 0))
        self.handles.extend([read, write])
        return read, write

    def read(self):
        buffer = ctypes.create_string_buffer(8192)
        count = wt.DWORD()
        while kernel.ReadFile(self.read_out, buffer, len(buffer), ctypes.byref(count), None) and count.value:
            self.chunks.append(buffer.raw[:count.value])

    def output(self):
        return b"".join(self.chunks).decode("utf8", errors="replace")

    def expect(self, marker, offset=0, timeout=8):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if marker in self.output()[offset:]:
                return
            time.sleep(0.03)
        raise AssertionError(f"ConPTY did not produce {marker!r}:\n{self.output()}")

    def send(self, keys):
        offset = len(self.output())
        data = keys.encode("utf8")
        count = wt.DWORD()
        self.check(kernel.WriteFile(self.write_in, data, len(data), ctypes.byref(count), None))
        if count.value != len(data):
            raise OSError("Partial ConPTY input write")
        return offset

    def finish(self, timeout=8):
        if kernel.WaitForSingleObject(self.process.process, timeout * 1000) != 0:
            raise AssertionError(f"ConPTY process remained blocked:\n{self.output()}")
        code = wt.DWORD()
        self.check(kernel.GetExitCodeProcess(self.process.process, ctypes.byref(code)))
        return code.value

    def close(self):
        if self.process.process:
            if kernel.WaitForSingleObject(self.process.process, 0) != 0:
                kernel.TerminateProcess(self.process.process, 1)  # Only this harness's child.
                kernel.WaitForSingleObject(self.process.process, 2000)
            kernel.CloseHandle(self.process.thread)
            kernel.CloseHandle(self.process.process)
        if self.console:
            kernel.ClosePseudoConsole(self.console)
        for handle in self.handles:
            kernel.CloseHandle(handle)
        if self.reader:
            self.reader.join(timeout=2)
        if self.attributes_initialized:
            kernel.DeleteProcThreadAttributeList(self.attributes)
        (self.fixture.work / "conpty-output.txt").write_text(self.output(), encoding="utf8")

    def __enter__(self):
        return self

    def __exit__(self, *unused):
        self.close()


@unittest.skipUnless(os.name == "nt", "Windows ConPTY only")
class Confirmations(unittest.TestCase):
    def setUp(self):
        self.fixture = packages.Packages(methodName="runTest")
        self.fixture.setUp()

    def launch(self, *args):
        return PtyProcess([str(packages.JLS), "--no-color", *args], self.fixture)

    def test_powershell_y_enter_installs(self):
        shell = str(Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/powershell.exe")
        script = "& '" + str(packages.JLS).replace("'", "''") + "' --no-color install hello; exit $LASTEXITCODE"
        with PtyProcess([shell, "-NoLogo", "-NoProfile", "-Command", script], self.fixture) as child:
            child.expect("Deseja continuar?")
            child.send("y\r")  # Actual Enter key, never a simulated pipe LF.
            child.expect("atualizados com sucesso")
            self.assertEqual(child.finish(), 0)
        lock = json.loads((self.fixture.project / "jls.lock").read_text())
        self.assertEqual(lock["packages"][0]["name"], "hello")

    def test_enter_default_and_uninstall_cancel(self):
        with self.launch("install", "hello") as child:
            child.expect("Deseja continuar?")
            child.send("\r")
            child.expect("atualizados com sucesso")
            self.assertEqual(child.finish(), 0)
        before = self.fixture.snapshot()
        with self.launch("uninstall", "hello") as child:
            child.expect("Deseja continuar?")
            child.send("\r")
            child.expect("cancelada")
            self.assertEqual(child.finish(), 0)
        self.assertEqual(before, self.fixture.snapshot())

    def test_invalid_answer_then_portuguese_cancel(self):
        with self.launch("install", "hello") as child:
            child.expect("Deseja continuar?")
            child.send("talvez\r")
            child.expect("Responda y/sim")
            child.send("não\r")
            child.expect("cancelada")
            self.assertEqual(child.finish(), 0)
        self.assertEqual(self.fixture.snapshot(), self.fixture.initial)

    def test_repl_confirmation_restores_line_editor(self):
        with self.launch("repl") as child:
            child.expect("jls>")
            plan_offset = child.send("install hello\r")
            child.expect("Plano de instalacao", plan_offset)
            child.expect("Deseja continuar?", plan_offset)
            install_offset = child.send("sim\r")
            child.expect("atualizados com sucesso", install_offset)
            child.expect("jls>", install_offset)
            offset = child.send('mostrar("INTERACTIVE_" + "REPL_PASS")\r')
            child.expect("INTERACTIVE_REPL_PASS", offset)
            # The prompt printed after installation may still arrive after
            # send(). Only the prompt following the command's actual result
            # proves that execution has returned to the line editor.
            result_end = child.output().index("INTERACTIVE_REPL_PASS", offset) + len("INTERACTIVE_REPL_PASS")
            child.expect("jls>", result_end)
            cancel_offset = child.send("\x03")
            child.expect("^C", cancel_offset)
            child.expect("jls>", cancel_offset)
            child.send("sair\r")
            self.assertEqual(child.finish(), 0)
        self.assertTrue((self.fixture.project / "jls.lock").is_file())

    def test_ctrl_c_cancels_cli_without_installation(self):
        with self.launch("install", "hello") as child:
            child.expect("Deseja continuar?")
            child.send("\x03")
            self.assertNotEqual(child.finish(), 0)
        self.assertEqual(self.fixture.snapshot(), self.fixture.initial)


if __name__ == "__main__":
    unittest.main(verbosity=2)
