"""End-to-end checks for the Style V3 value/parser/renderer contract."""

from __future__ import annotations

import os
import subprocess
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
JLS = Path(os.environ["JLS_TEST_EXE"])
STYLE_TEST = ROOT / "tests" / "modules" / "style" / "style_v3.test.jls"


def run(*args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [str(JLS), *args], cwd=ROOT, text=True, encoding="utf-8",
        errors="replace", capture_output=True, timeout=30,
    )


result = run("--no-color", "run", str(STYLE_TEST))
output = result.stdout + result.stderr
if result.returncode != 0:
    raise SystemExit(f"Style V3 runtime failed ({result.returncode}):\n{output}")
if "STYLE_V3_OK" not in output:
    raise SystemExit(f"Style V3 completion marker missing:\n{output}")
if "✗" in output or output.count("✓") != 4:
    raise SystemExit(f"Expected four passing JLScript assertions and no failures:\n{output}")
if "\x1b[" in output:
    raise SystemExit(f"--no-color leaked ANSI from a styled value:\n{output!r}")

for fixture, expected in (
    ("style_v3_invalid_context.jls", "StylePropertyContextError"),
    ("style_v3_invalid_side_effect.jls", "StyleSideEffectError"),
    ("style_v3_invalid_property.jls", "StylePropertyError"),
    ("style_v3_invalid_boolean.jls", "StyleValueError"),
):
    failure = run("--no-color", "run", str(STYLE_TEST.parent / fixture))
    failure_output = failure.stdout + failure.stderr
    if failure.returncode == 0 or expected not in failure_output:
        raise SystemExit(f"Expected {expected} from {fixture}:\n{failure_output}")
    if fixture in ("style_v3_invalid_context.jls", "style_v3_invalid_property.jls", "style_v3_invalid_boolean.jls"):
        lint = run("--no-color", "lint", str(STYLE_TEST.parent / fixture))
        lint_output = lint.stdout + lint.stderr
        if lint.returncode == 0 or expected not in lint_output:
            raise SystemExit(f"jls lint missed {expected} in {fixture}:\n{lint_output}")

with tempfile.TemporaryDirectory(prefix="jls-style-v3-") as temporary:
    source = Path(temporary) / "compact.jls"
    source.write_text('va mensagem = "ok"\nmensagem.style{cor:#fff;negrito:true}\n', encoding="utf-8")
    formatted = run("--no-color", "fmt", str(source))
    if formatted.returncode != 0:
        raise SystemExit(f"jls fmt rejected the compact Style V3 syntax:\n{formatted.stdout}{formatted.stderr}")
    expected = 'va mensagem = "ok"\nmensagem.style {\n    cor: #fff\n    negrito: true\n}\n'
    if source.read_text(encoding="utf-8") != expected:
        raise SystemExit(f"Unexpected formatted Style V3 block:\n{source.read_text(encoding='utf-8')!r}")
    lint = run("--no-color", "lint", str(source))
    if lint.returncode != 0:
        raise SystemExit(f"jls lint rejected formatted Style V3 syntax:\n{lint.stdout}{lint.stderr}")

print("STYLE_V3_INTEGRATION_OK: 4 cases, formatter, lint, no-color, context/type/property/side-effect diagnostics")
