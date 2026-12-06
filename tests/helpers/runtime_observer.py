"""Isolated VS Code regression observer. Never loaded by distributed code."""
import json
import os
from pathlib import Path
import sys

sys.path.insert(0, os.environ['JLS_FIXTURE_PACKAGE_ROOT'])
from JLS_AI.integration import runtime_input

original = runtime_input.run_runtime
project = Path(os.environ['JLS_TEST_PROJECT'])

def observed(argv, *args, **kwargs):
    selected = any(Path(str(value)).name == 'smart-ai.jls' for value in argv)
    if selected:
        (project/'smart-ai-ready.txt').write_text('ready', encoding='utf8')
    # Preserve all real execution, process limits, stdin and permission behavior.
    result = original(argv, *args, **kwargs)
    if selected:
        (project/'smart-ai-result.txt').write_text(json.dumps({
            'exitCode': result.returncode, 'stdout': result.stdout, 'stderr': result.stderr,
        }, ensure_ascii=False), encoding='utf8')
    return result

runtime_input.run_runtime = observed
