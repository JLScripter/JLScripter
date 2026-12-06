#!/usr/bin/env bash
# Private releases: download with the user's existing GitHub login, never a public source archive.
set -euo pipefail
fail() { printf '[JLS] %s\n' "$1" >&2; exit 1; }
PYTHON="${JLS_PYTHON:-python3}"
command -v "$PYTHON" >/dev/null 2>&1 || fail 'Instale Python 3.10+ (python3) antes de executar este instalador.'
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
if [ -f "$SCRIPT_DIR/install_runtime.py" ]; then
  exec "$PYTHON" "$SCRIPT_DIR/install_runtime.py" "$@"
fi
REPOSITORY='JLScripter/JLScripter'; VERSION='latest'
ARGS=("$@")
while [ "$#" -gt 0 ]; do
  case "$1" in
    --repository) [ "$#" -ge 2 ] || fail 'Falta --repository dono/nome.'; REPOSITORY="$2"; shift 2 ;;
    --version) [ "$#" -ge 2 ] || fail 'Falta --version.'; VERSION="$2"; shift 2 ;;
    *) shift ;;
  esac
done
command -v gh >/dev/null 2>&1 || fail 'Downloads privados exigem gh. Instale GitHub CLI, execute gh auth login e tente novamente.'
TMP_INSTALL="$(mktemp -d "${TMPDIR:-/tmp}/jls-bootstrap.XXXXXXXX")"
trap 'rm -rf -- "$TMP_INSTALL"' EXIT
DOWNLOAD=(gh release download --repo "$REPOSITORY" --dir "$TMP_INSTALL" --pattern install_runtime.py --pattern SHA256SUMS.txt)
if [ "$VERSION" != latest ]; then DOWNLOAD+=("v${VERSION#v}"); fi
"${DOWNLOAD[@]}" || fail 'Nao foi possivel baixar o instalador privado; confira o login e os assets da release.'
"$PYTHON" - "$TMP_INSTALL" <<'PY'
import hashlib,pathlib,re,sys
root=pathlib.Path(sys.argv[1]); expected=[]
for line in (root/'SHA256SUMS.txt').read_text(encoding='utf-8-sig').splitlines():
    m=re.fullmatch(r'([a-fA-F0-9]{64})\s+\*?install_runtime\.py',line.strip())
    if m: expected.append(m[1].lower())
if len(expected)!=1 or hashlib.sha256((root/'install_runtime.py').read_bytes()).hexdigest()!=expected[0]:
    raise SystemExit('SHA-256 do instalador invalido.')
PY
"$PYTHON" "$TMP_INSTALL/install_runtime.py" "${ARGS[@]}"
