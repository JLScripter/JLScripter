"""Verify editor/build agreement and optionally compile each src header alone.

Uses the real CMake compilation database, compiler and flags, never a parallel
toolchain. Reports are retained under artifacts/source-audit/.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import ctypes
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import uuid


def command_arguments(entry):
    if "arguments" in entry:
        return entry["arguments"]
    if os.name != "nt":
        return shlex.split(entry["command"])
    shell = ctypes.WinDLL("shell32", use_last_error=True)
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    shell.CommandLineToArgvW.argtypes = [ctypes.c_wchar_p, ctypes.POINTER(ctypes.c_int)]
    shell.CommandLineToArgvW.restype = ctypes.POINTER(ctypes.c_wchar_p)
    kernel.LocalFree.argtypes = [ctypes.c_void_p]
    count = ctypes.c_int()
    values = shell.CommandLineToArgvW(entry["command"], ctypes.byref(count))
    if not values:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        return [values[index] for index in range(count.value)]
    finally:
        kernel.LocalFree(values)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--headers", action="store_true")
    parser.add_argument("--jobs", type=int, default=2)
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[3]
    build = args.build.resolve()
    database = json.loads((build / "compile_commands.json").read_text(encoding="utf8"))
    properties = json.loads((repo / ".vscode/c_cpp_properties.json").read_text(encoding="utf8"))
    settings = json.loads((repo / ".vscode/settings.json").read_text(encoding="utf8"))
    windows = next(item for item in properties["configurations"] if item["name"] == "Win32")
    expected = re.search(r"set\(CMAKE_CXX_STANDARD\s+(\d+)\)", (repo / "CMakeLists.txt").read_text(encoding="utf8")).group(1)
    if windows["cppStandard"] != "c++" + expected:
        raise AssertionError("Editor C++ standard differs from CMake")
    if settings.get("C_Cpp.errorSquiggles", "enabled") != "enabled":
        raise AssertionError("Editor diagnostics must not be hidden")
    if windows.get("defines"):
        raise AssertionError("Fallback must not invent build macros (_DEBUG/UNICODE)")
    commands = windows["compileCommands"]
    if isinstance(commands, str):
        commands = [commands]
    if "${workspaceFolder}/build/compile_commands.json" not in commands:
        raise AssertionError("Editor must consume the CMake compilation database")

    source_files = {path.resolve() for path in (repo / "src").rglob("*.cpp")}
    entries = {Path(entry["file"]).resolve(): entry for entry in database
               if Path(entry["file"]).resolve() in source_files
               and "jls.dir" in entry.get("output", entry.get("command", ""))}
    missing = source_files - entries.keys()
    if missing:
        raise AssertionError("Sources absent from CMake: " + ", ".join(map(str, sorted(missing))))
    for entry in entries.values():
        arguments = command_arguments(entry)
        if not any(value in ("-std=c++" + expected, "/std:c++" + expected) for value in arguments):
            raise AssertionError("Different C++ standard in: " + entry["file"])
    reference = entries[(repo / "src/main.cpp").resolve()]
    arguments = command_arguments(reference)
    compiler = Path(arguments[0]).resolve()
    if os.name == "nt" and Path(windows["compilerPath"]).resolve() != compiler:
        raise AssertionError("Editor compiler differs from CMake")

    flags = []
    index = 1
    while index < len(arguments):
        value = arguments[index]
        if value in ("-o", "-MF", "-MT", "-MQ"):
            index += 2
            continue
        if value not in ("-c", "-MD", "-MMD") and Path(value).resolve() != (repo / "src/main.cpp").resolve():
            flags.append(value)
        index += 1
    work = repo / "artifacts/source-audit" / ("headers-" + uuid.uuid4().hex)
    work.mkdir(parents=True)
    report = dict(compiler=str(compiler), standard="c++" + expected,
                  sourceUnits=len(entries), headers=[], failures=[])
    creation = dict(creationflags=subprocess.CREATE_NO_WINDOW) if os.name == "nt" else {}

    def check(name, source):
        result = subprocess.run([str(compiler), *flags, "-fsyntax-only", "-x", "c++", "-"],
                                input=source, cwd=reference["directory"], capture_output=True,
                                text=True, encoding="utf8", errors="replace", timeout=60, **creation)
        if result.returncode:
            return name, result.stdout + result.stderr
        return name, ""

    # Actual compiler proves the path/UTF-8 contract that caused the screenshot.
    probe = '#include <filesystem>\n#include <string>\n#include <type_traits>\n#include <utility>\nstatic_assert(std::is_same_v<decltype(std::declval<std::filesystem::path>().u8string()), std::string>);\n'
    name, error = check("filesystem-u8string-contract", probe)
    if error:
        report["failures"].append(dict(file=name, diagnostic=error))
    if args.headers:
        headers = sorted(path for path in (repo / "src").rglob("*") if path.suffix in (".hpp", ".h"))
        with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as executor:
            futures = {executor.submit(check, header.relative_to(repo / "src").as_posix(),
                       '#include "' + header.relative_to(repo / "src").as_posix() + '"\n'): header for header in headers}
            for position, future in enumerate(as_completed(futures), 1):
                name, error = future.result()
                report["headers"].append(name)
                if error:
                    report["failures"].append(dict(file=name, diagnostic=error))
                    print(f"FAIL {name}\n{error}", flush=True)
                elif position % 20 == 0 or position == len(headers):
                    print(f"Headers checked: {position}/{len(headers)}", flush=True)
    report["status"] = "FAIL" if report["failures"] else "PASS"
    (work / "report.json").write_text(json.dumps(report, indent=2), encoding="utf8")
    print(f'{report["status"]}: {len(entries)} src units; {len(report["headers"])} standalone headers; report {work / "report.json"}')
    return int(bool(report["failures"]))


if __name__ == "__main__":
    sys.exit(main())
