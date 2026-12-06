"""Translate only recognized CMake static archive recipes, never arbitrary shell."""

import os, re, shlex, pathlib
from native_response import argv_windows, segments, WRAPPER


def encode(x):
    return x.encode("utf-8").hex() or "-"


def basename(x):
    return x.replace("\\", "/").rsplit("/", 1)[-1].lower().removesuffix(".exe")


def translate(command, rule, output, windows=None):
    if windows is None:
        windows = os.name == "nt"
    if "STATIC_LIBRARY_LINKER" not in rule.upper():
        return command
    if command.startswith("@jls-native "):
        return command
    body = command.strip()
    wrapper = WRAPPER.fullmatch(body) if windows else None
    if wrapper:
        body = wrapper.group(2)
    parts = segments(body)[::2] if windows else re.split(r"\s*&&\s*", body)
    items = []
    for part in parts:
        part = part.strip()
        if part in (":", "cd .", "cd /d ."):
            continue
        if not part or any(
            c in part for c in ("\r", "\n", "%", "!", "^", "`", "$", ";", "|", "<", ">")
        ):
            return command
        try:
            tokens = argv_windows(part) if windows else shlex.split(part)
        except ValueError:
            return command
        items.append(tokens)
    if len(items) not in (2, 3):
        return command
    rm, ar = items[:2]
    ran = items[2] if len(items) == 3 else []
    if (
        len(rm) != 5
        or basename(rm[0]) != "cmake"
        or rm[1:4] not in (["-E", "rm", "-f"], ["-E", "remove", "-f"])
    ):
        return command
    if (
        len(ar) < 4
        or not re.fullmatch(
            r"(?:[\w.-]+-)?(?:gcc-ar|llvm-ar|ar)(?:-[\d.]+)?", basename(ar[0])
        )
        or ar[1] not in ("qc", "cr", "rc", "rcs", "crs", "qcs")
    ):
        return command
    norm = lambda x: (
        x.replace("\\", "/").removeprefix("./").lower()
        if windows
        else x.removeprefix("./")
    )
    if norm(rm[4]) != norm(output) or norm(ar[2]) != norm(output):
        return command
    if ran and (
        len(ran) != 2
        or not re.fullmatch(
            r"(?:[\w.-]+-)?(?:gcc-ranlib|llvm-ranlib|ranlib)(?:-[\d.]+)?",
            basename(ran[0]),
        )
        or norm(ran[1]) != norm(output)
    ):
        return command
    if any(x.startswith("@") or x.startswith("-") for x in ar[3:]):
        return command
    return "@jls-native archive " + " ".join(
        map(encode, [output, ran[0] if ran else "", ar[0], ar[1], *ar[3:]])
    )
