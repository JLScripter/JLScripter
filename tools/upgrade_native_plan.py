"""Upgrade existing plan without configuring or executing CMake/Ninja."""

import argparse, os, pathlib, sys
from native_archive import translate, encode
from native_response import shorten_link


def patch(path):
    path = pathlib.Path(path).resolve()
    st = path.stat()
    raw = path.read_bytes()
    lines = raw.decode("utf-8").splitlines()
    if not lines or lines[0] != "JLS_NATIVE_BUILD_V2":
        raise ValueError("plano invalido")

    def dec(s):
        return "" if s == "-" else bytes.fromhex(s).decode("utf-8")

    build = None
    changes = 0
    remaining = []
    i = 0
    while i < len(lines):
        f = lines[i].split()
        if f and f[0] == "BUILD":
            build = pathlib.Path(dec(f[1]))
            if (build / ".jls-native" / "lock").exists():
                raise ValueError("build em andamento ou lock anterior")
        if f and f[0] == "TASK":
            if build is None or len(f) != 4:
                raise ValueError("TASK invalida")
            j = i + 1
            outputs = []
            while j < len(lines) and lines[j] != "END":
                t = lines[j].split()
                if t and t[0] == "OUT":
                    outputs.append(dec(t[1]))
                j += 1
            if j == len(lines) or not outputs:
                raise ValueError("TASK incompleta")
            rule, cmd = dec(f[1]), dec(f[2])
            new = translate(cmd, rule, outputs[0])
            new = shorten_link(new, rule, build)
            if new != cmd:
                lines[i] = " ".join(["TASK", f[1], encode(new), encode("no")])
                changes += 1
                print("[OK] " + outputs[0])
            if (
                "cmake.exe" in new.lower()
                or "cmake -" in new.lower()
                or 'cmake" -' in new.lower()
            ):
                remaining.append(outputs[0])
            i = j
        i += 1
    if changes:
        backup = path.with_name(path.name + ".before-build04")
        if not backup.exists():
            backup.write_bytes(raw)
        tmp = path.with_name(path.name + ".build04-tmp")
        tmp.write_text("\n".join(lines) + "\n", encoding="utf-8")
        os.utime(tmp, ns=(st.st_atime_ns, st.st_mtime_ns))
        tmp.replace(path)
    print(
        f"[PLAN] {changes} alteradas; {len(remaining)} com CMake: "
        + ", ".join(remaining)
    )
    return 1 if remaining else 0


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--plan", default="jls-native-build.plan")
    a = p.parse_args()
    try:
        sys.exit(patch(a.plan))
    except (OSError, ValueError) as e:
        sys.exit("[ERRO] " + str(e))
