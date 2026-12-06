"""OS resource limits for the restricted interpreter subprocess only."""

import ctypes
import os


class ProcessLimits:
    def __init__(self, process, *, memory=256 * 1024 * 1024, process_count=1):
        self.handle = None
        if os.name != "nt":
            import resource

            if not hasattr(resource, "prlimit"):
                raise PermissionError(
                    "Limite de memória indisponível neste sistema; execução pela IA recusada."
                )
            resource.prlimit(process.pid, resource.RLIMIT_AS, (memory, memory))
            return
        from ctypes import wintypes as w

        class Basic(ctypes.Structure):
            _fields_ = [
                ("processTime", ctypes.c_longlong),
                ("jobTime", ctypes.c_longlong),
                ("flags", w.DWORD),
                ("minWorking", ctypes.c_size_t),
                ("maxWorking", ctypes.c_size_t),
                ("activeProcesses", w.DWORD),
                ("affinity", ctypes.c_size_t),
                ("priority", w.DWORD),
                ("scheduling", w.DWORD),
            ]

        class IO(ctypes.Structure):
            _fields_ = [
                (name, ctypes.c_ulonglong)
                for name in (
                    "reads",
                    "writes",
                    "others",
                    "readBytes",
                    "writeBytes",
                    "otherBytes",
                )
            ]

        class Extended(ctypes.Structure):
            _fields_ = [
                ("basic", Basic),
                ("io", IO),
                ("processMemory", ctypes.c_size_t),
                ("jobMemory", ctypes.c_size_t),
                ("peakProcess", ctypes.c_size_t),
                ("peakJob", ctypes.c_size_t),
            ]

        api = ctypes.WinDLL("kernel32", use_last_error=True)
        api.CreateJobObjectW.argtypes = [ctypes.c_void_p, w.LPCWSTR]
        api.CreateJobObjectW.restype = w.HANDLE
        api.SetInformationJobObject.argtypes = [
            w.HANDLE,
            ctypes.c_int,
            ctypes.c_void_p,
            w.DWORD,
        ]
        api.AssignProcessToJobObject.argtypes = [w.HANDLE, w.HANDLE]
        api.CloseHandle.argtypes = [w.HANDLE]
        self.api = api
        self.handle = api.CreateJobObjectW(None, None)
        if not self.handle:
            raise PermissionError("Não foi possível criar limites de execução Windows.")
        limits = Extended()
        limits.basic.flags = (
            0x2000 | 0x100 | 0x8
        )  # kill-on-close, process memory, active processes
        limits.basic.activeProcesses = process_count
        limits.processMemory = memory
        if not api.SetInformationJobObject(
            self.handle, 9, ctypes.byref(limits), ctypes.sizeof(limits)
        ) or not api.AssignProcessToJobObject(
            self.handle, w.HANDLE(int(process._handle))
        ):
            self.close()
            raise PermissionError(
                "Limites de execução indisponíveis; programa recusado."
            )

    def close(self):
        if self.handle:
            self.api.CloseHandle(self.handle)
            self.handle = None
