"""Exercise the portable executable with only system programs on PATH."""
import os
import base64
import hashlib
import io
import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import threading
from types import SimpleNamespace
from zipfile import ZipFile


def shell(exe, cwd, env, *args, expected=0, stdin=None):
    result = subprocess.run(
        [str(exe), *args], input=stdin, cwd=cwd, env=env, encoding="utf-8",
        errors="replace", capture_output=True, timeout=20,
    )
    assert result.returncode == expected, (args, result.returncode, result.stdout, result.stderr)
    return result


def windows_pty(exe, cwd, env):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packages"))
    from test_confirmation_windows import PtyProcess
    fixture = SimpleNamespace(env=env | {"TERM_PROGRAM": "vscode"}, project=cwd, index=cwd, work=cwd)
    with PtyProcess([str(exe)], fixture) as session:
        session.expect("jlshell ")
        offset = session.send(".ver\t\r")
        session.expect("JLShell ", offset)
        offset = session.send("ping -n 30 127.0.0.1\r")
        session.expect("TTL=", offset)
        offset = session.send("\x03")
        session.expect("jlshell ", offset)
        offset = session.send(".status\r")
        session.expect("Codigo: ", offset)
        session.send("sair\r")
        assert session.finish() == 0
    assert "ping -n 30 127.0.0.1" in Path(env["JLS_HISTORY_PATH"]).read_text(encoding="utf-8")
    print("PASS real ConPTY completion, foreground Ctrl+C and persistent history")


def npm_registry(exe, cwd, env):
    node = shutil.which("node")
    npm = shutil.which("npm.cmd" if os.name == "nt" else "npm")
    if not node or not npm:
        print("SKIP npm adapter: Node.js or npm unavailable")
        return
    project = cwd / "npm fixture"
    project.mkdir()
    env = env | {
        "PATH": os.pathsep.join((env["PATH"], str(Path(node).parent), str(Path(npm).parent))),
        "npm_config_cache": str(project / "cache"),
        "npm_config_userconfig": str(project / "npmrc"),
        "npm_config_update_notifier": "false",
        "npm_config_fetch_retries": "0",
        "npm_config_fund": "false",
    }
    (project / "npmrc").touch()
    (project / "package.json").write_text('{"name":"local-fixture","version":"1.0.0"}', encoding="utf-8")
    package = {"name": "jlshell-fixture", "version": "1.0.0",
               "scripts": {"install": 'node -e "require(\'fs\').writeFileSync(\'unexpected\',\'script\')"'}}
    archive = io.BytesIO()
    with tarfile.open(mode="w:gz", fileobj=archive) as tar:
        contents = json.dumps(package).encode()
        entry = tarfile.TarInfo("package/package.json")
        entry.size = len(contents)
        tar.addfile(entry, io.BytesIO(contents))
    payload = archive.getvalue()

    class Registry(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path == "/jlshell-fixture":
                origin = f"http://127.0.0.1:{self.server.server_port}"
                metadata = package | {"dist": {"tarball": origin + "/package.tgz",
                    "integrity": "sha512-" + base64.b64encode(hashlib.sha512(payload).digest()).decode()}}
                body = json.dumps({"name": package["name"], "dist-tags": {"latest": "1.0.0"},
                                   "versions": {"1.0.0": metadata}}).encode()
            elif self.path == "/package.tgz":
                body = payload
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Content-Type", "application/json" if self.path.endswith("fixture") else "application/octet-stream")
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Registry) as registry:
        thread = threading.Thread(target=registry.serve_forever, daemon=True)
        thread.start()
        try:
            env["npm_config_registry"] = f"http://127.0.0.1:{registry.server_port}/"
            shell(exe, project, env, "-c", "jls install npm:jlshell-fixture@1.0.0")
            assert (project / "package-lock.json").is_file()
            assert (project / "node_modules/jlshell-fixture/package.json").is_file()
            assert not (project / "node_modules/jlshell-fixture/unexpected").exists()
            assert "jlshell-fixture@1.0.0" in shell(exe, project, env, "-c", ".pkg list npm").stdout
            shell(exe, project, env, "-c", ".pkg remove npm:jlshell-fixture")
            assert not (project / "node_modules/jlshell-fixture").exists()
        finally:
            registry.shutdown()
            thread.join(timeout=5)
    print("PASS actual npm install/list/remove through a local registry, lockfile and install scripts disabled")


def pip_wheel(exe, cwd, env):
    venv = cwd / "venv"
    created = subprocess.run([sys.executable, "-m", "venv", str(venv)], capture_output=True, timeout=35)
    if created.returncode != 0:
        print("SKIP pip adapter: test Python cannot create a virtual environment")
        return
    source = cwd / "wheels"
    source.mkdir()
    distinfo = "jlshell_fixture_pip-1.0.0.dist-info"
    with ZipFile(source / "jlshell_fixture_pip-1.0.0-py3-none-any.whl", "w") as wheel:
        wheel.writestr(f"{distinfo}/METADATA", "Metadata-Version: 2.1\nName: jlshell-fixture-pip\nVersion: 1.0.0\n")
        wheel.writestr(f"{distinfo}/WHEEL", "Wheel-Version: 1.0\nRoot-Is-Purelib: true\nTag: py3-none-any\n")
        wheel.writestr(f"{distinfo}/RECORD", "")
    executables = venv / ("Scripts" if os.name == "nt" else "bin")
    env = env | {"PATH": str(executables) + os.pathsep + env["PATH"], "VIRTUAL_ENV": str(venv),
                 "PIP_CONFIG_FILE": os.devnull, "PIP_NO_INDEX": "1", "PIP_FIND_LINKS": source.as_uri()}
    shell(exe, cwd, env, "-c", "jls install pip:jlshell-fixture-pip==1.0.0")
    assert "jlshell-fixture-pip" in shell(exe, cwd, env, "-c", ".pkg list pip").stdout
    shell(exe, cwd, env, "-c", ".pkg remove pip:jlshell-fixture-pip", stdin="y\n")
    assert "jlshell-fixture-pip" not in shell(exe, cwd, env, "-c", ".pkg list pip").stdout
    print("PASS actual pip install/list/remove from a local wheel in a virtual environment")


def main():
    source = Path(sys.argv[1]).resolve()
    windows = os.name == "nt"
    with tempfile.TemporaryDirectory(prefix="jlshell-") as directory:
        root = Path(directory)
        project = root / "projeto ação"
        project.mkdir()
        exe = root / source.name
        shutil.copy2(source, exe)
        history = root / "history"
        env = dict(os.environ, NO_COLOR="1", JLS_HISTORY_PATH=str(history))
        env.pop("JLS_EXECUTABLE", None)
        env["PATH"] = str(Path(os.environ["SystemRoot"]) / "System32") if windows else "/usr/bin:/bin"
        version = shell(exe, project, env, "--version").stdout
        assert version.startswith("JLShell "), version
        assert "projeto ação" in shell(exe, project, env, "-c", "pwd").stdout
        assert "opcional, ausente" in shell(exe, project, env, "-c", "toolchain detect").stdout
        shell(exe, project, env, "-c", "jls version", expected=2)
        shell(exe, project, env, expected=2, stdin="echo unsafe > should-not-run.txt\n")
        assert not (project / "should-not-run.txt").exists()

        line = 'echo portable-alpha|findstr portable-alpha > "pipe result.txt"' if windows else (
            "printf 'portable-alpha\\n' | grep portable-alpha > 'pipe result.txt'"
        )
        shell(exe, project, env, "-c", line)
        assert (project / "pipe result.txt").read_text().strip() == "portable-alpha"

        profile = project / "profile.txt"
        tool = "cmd.exe /D /C echo" if windows else "echo"
        profile.write_text(f"theme mono\nalias dizer {tool}\nhistory off\n", encoding="utf-8")
        assert "ALIAS" in shell(exe, project, env, "--profile", str(profile), "-c", "dizer ALIAS").stdout
        profile.write_text("echo nao-deve-executar > profile-leak.txt\n", encoding="utf-8")
        shell(exe, project, env, "--profile", str(profile), "-c", "pwd", expected=2)
        assert not (project / "profile-leak.txt").exists()

        (project / "sub").mkdir()
        value = "echo %JLSHELL_TEST%" if windows else "printf '%s\\n' \"$JLSHELL_TEST\""
        slow = 'cmd.exe /D /C "ping -n 30 127.0.0.1 > nul"' if windows else "sleep 30"
        quick = 'cmd.exe /D /C "exit 0"' if windows else "true"
        script = project / "script.jlsh"
        script.write_text("\n".join([
            "cd sub", ".env JLSHELL_TEST confirmado", f"{value} > env.txt",
            ".unset JLSHELL_TEST", ".env JLSHELL_TEST",
            f".start {slow}", ".jobs", ".stop 1", f".start {quick}", ".wait 2",
        ]), encoding="utf-8")
        result = shell(exe, project, env, "--script", str(script))
        assert "Tarefa 1" in result.stdout and "Tarefa 2 terminou: 0" in result.stdout, result.stdout
        assert (project / "sub/env.txt").read_text().strip() == "confirmado"
        script.write_text(f".start {slow}\n.wait 1 20\n", encoding="utf-8")
        assert "continua em segundo plano" in shell(exe, project, env, "--script", str(script), expected=124).stderr
        script.write_text("exit /b 27\n" if windows else "exit 27\n", encoding="utf-8")
        # The native builtin exit is reserved. ! selects the system shell.
        script.write_text("!" + script.read_text(), encoding="utf-8")
        shell(exe, project, env, "--script", str(script), expected=27)
        assert not history.exists(), "Batch and denied input must not persist to history"
        shell(exe, project, env, "-c", ".pkg install npm:file:local", expected=2)
        shell(exe, project, env, "-c", ".pkg install pip:https://example.invalid/package.whl", expected=2)
        if windows:
            windows_pty(exe, project, env)
        npm_registry(exe, project, env)
        pip_wheel(exe, project, env)
    print("PASS standalone without jls, Unicode directory, tools, piping, redirection, profile, aliases, environment, jobs and status")


if __name__ == "__main__":
    main()

