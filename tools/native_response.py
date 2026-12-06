"""Shorten GCC/Clang linker commands without dropping any arguments."""

import argparse
import hashlib
import os
import pathlib
import re
import sys

LIMIT = 7000  # Leave room for cmd.exe /S /C and shell wrappers.
DRIVER = re.compile(
    r"(?i)(?:^|[/\\])(?:[\w.-]+-)?(?:c\+\+|g\+\+|gcc|clang\+\+|clang|cc)(?:-[\d.]+)?(?:\.exe)?$"
)
WRAPPER = re.compile(
    r'(?is)^((?:"[^"\r\n]*cmd\.exe"|\S*cmd(?:\.exe)?)\s+(?:/[sd]\s+)*/c\s+)"(.*)"$'
)


def argv_windows(s):
    """Decode CRT-style Windows command arguments; no shell expansion."""
    out = []
    i = 0
    while i < len(s):
        while i < len(s) and s[i].isspace():
            i += 1
        if i == len(s):
            break
        arg = []
        quoted = False
        while i < len(s):
            if s[i].isspace() and not quoted:
                break
            n = 0
            while i < len(s) and s[i] == "\\":
                n += 1
                i += 1
            if i < len(s) and s[i] == '"':
                arg.append("\\" * (n // 2))
                if n % 2:
                    arg.append('"')
                elif quoted and i + 1 < len(s) and s[i + 1] == '"':
                    arg.append('"')
                    i += 1
                else:
                    quoted = not quoted
                i += 1
            else:
                arg.append("\\" * n)
                if i == len(s) or (s[i].isspace() and not quoted):
                    break
                arg.append(s[i])
                i += 1
        if quoted:
            raise ValueError("aspas incompletas no comando do linker")
        out.append("".join(arg))
    return out


def segments(s):
    """Split only unquoted &&; reject other shell operators in a linker segment."""
    out = []
    start = 0
    i = 0
    quoted = False
    while i < len(s):
        c = s[i]
        if c == '"':
            quoted = not quoted
        if not quoted and s[i : i + 2] == "&&":
            out.extend([s[start:i], "&&"])
            i += 2
            start = i
            continue
        i += 1
    if quoted:
        raise ValueError("aspas incompletas no comando do linker")
    return out + [s[start:]]


def gcc_quote(arg):
    return '"' + arg.replace("\\", "\\\\").replace('"', '\\"') + '"'


def shorten_link(command, rule, build):
    if len(command.encode("utf-16-le")) // 2 < LIMIT or "LINKER" not in rule.upper():
        return command
    # CMake on Windows usually wraps link commands in cmd.exe /C "cd . && ... && cd .".
    wrapper = WRAPPER.fullmatch(command.strip())
    body = wrapper.group(2) if wrapper else command
    pieces = segments(body)
    matches = []
    for i in range(0, len(pieces), 2):
        part = pieces[i]
        match = re.match(r'^(\s*)("[^"\r\n]+"|[^\s]+)(\s+)(.*?)(\s*)$', part, re.S)
        if not match:
            continue
        exe = match.group(2).strip('"')
        if DRIVER.search(exe):
            matches.append((i, match))
    if len(matches) != 1:
        raise ValueError(
            "linker longo nao reconhecido; nenhuma alteracao aplicada: " + rule
        )
    i, m = matches[0]
    raw = m.group(4)
    # Do not silently change commands depending on shell expansion or redirection.
    if any(c in raw for c in ("%", "!", "^", "\r", "\n")):
        raise ValueError("expansao de shell nao suportada no linker longo")
    quoted = False
    for c in raw:
        if c == '"':
            quoted = not quoted
        elif not quoted and c in "|<>&":
            raise ValueError("operador de shell nao suportado no linker longo")
    args = argv_windows(raw)
    if not args or any(a.startswith("@") for a in args):
        raise ValueError("argumentos de linker vazios ou response file aninhado")
    payload = ("\n".join(gcc_quote(a) for a in args) + "\n").encode("utf-8")
    name = "link-" + hashlib.sha256(payload).hexdigest()[:24] + ".rsp"
    folder = pathlib.Path(build).resolve() / ".jls-native"
    folder.mkdir(parents=True, exist_ok=True)
    rsp = folder / name
    if not rsp.exists() or rsp.read_bytes() != payload:
        rsp.write_bytes(payload)
    path = rsp.as_posix()
    if any(c in path for c in '%!^"\r\n'):
        raise ValueError("caminho do response file nao suportado")
    pieces[i] = m.group(1) + m.group(2) + m.group(3) + '@"' + path + '"' + m.group(5)
    result = "".join(pieces)
    if wrapper:
        result = wrapper.group(1) + '"' + result + '"'
    if len(result.encode("utf-16-le")) // 2 >= LIMIT:
        raise ValueError("comando continua longo apos response file")
    print(
        "[RSP] "
        + rule
        + ": "
        + str(len(command))
        + " -> "
        + str(len(result))
        + " caracteres; "
        + str(len(args))
        + " argumentos"
    )
    return result


def patch_plan(path):
    path = pathlib.Path(path).resolve()
    original_stat = path.stat()
    lines = path.read_text(encoding="utf-8").splitlines()
    if not lines or lines[0] != "JLS_NATIVE_BUILD_V2":
        raise ValueError("formato de plano invalido")
    build = None
    changed = 0
    for i, line in enumerate(lines):
        fields = line.split()
        if not fields:
            continue
        if fields[0] == "BUILD":
            build = pathlib.Path(bytes.fromhex(fields[1]).decode("utf-8"))
            if (build / ".jls-native" / "lock").exists():
                raise ValueError(
                    "build em andamento ou lock anterior; encerre o build antes de corrigir o plano"
                )
        if fields[0] == "TASK":
            if build is None or len(fields) != 4:
                raise ValueError("plano invalido")
            rule = bytes.fromhex(fields[1]).decode("utf-8")
            cmd = "" if fields[2] == "-" else bytes.fromhex(fields[2]).decode("utf-8")
            new = shorten_link(cmd, rule, build)
            if new != cmd:
                fields[2] = new.encode("utf-8").hex()
                fields[3] = "no".encode().hex()
                lines[i] = " ".join(fields)
                changed += 1
    if changed:
        backup = path.with_name(path.name + ".before-rsp")
        if not backup.exists():
            backup.write_bytes(path.read_bytes())
        tmp = path.with_name(path.name + ".rsp-tmp")
        tmp.write_text("\n".join(lines) + "\n", encoding="utf-8")
        os.utime(tmp, ns=(original_stat.st_atime_ns, original_stat.st_mtime_ns))
        tmp.replace(path)
        print(
            "[OK] "
            + str(changed)
            + " tarefa(s) ajustada(s). Cache preservado. Backup: "
            + str(backup)
        )
    else:
        print(
            "[INFO] Nenhum linker longo reconhecido no plano; verifique se ja foi corrigido."
        )
    return changed


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--plan", default="jls-native-build.plan")
    a = p.parse_args()
    try:
        patch_plan(a.plan)
    except (OSError, ValueError) as e:
        sys.exit("[ERRO] " + str(e))
