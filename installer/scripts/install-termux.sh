#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail
fail() { printf '[JLS] %s\n' "$1" >&2; exit 1; }
if [ "${1:-}" = --help ]; then
  printf 'Uso: bash install-termux.sh [opcoes do instalador]\n     bash install-termux.sh --source /caminho/checkout-privado\n'
  exit 0
fi
command -v pkg >/dev/null 2>&1 || fail 'Execute este script no Termux nativo.'
case "${PREFIX:-}" in /data/data/com.termux/files/usr|/data/user/0/com.termux/files/usr) ;; *) fail 'PREFIX Termux nao suportado.' ;; esac
[ "$(uname -m)" = aarch64 ] || fail 'O canal Termux preparado nesta etapa e ARM64.'
pkg install -y python gh openssl libarchive libcurl zlib
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
if [ "${1:-}" = --source ]; then
  [ "$#" = 2 ] || fail 'Use --source /caminho/checkout-privado.'
  SOURCE_DIR="$(cd -- "$2" && pwd -P)"
  [ -f "$SOURCE_DIR/CMakeLists.txt" ] && [ -f "$SOURCE_DIR/scripts/package_runtime.py" ] || fail 'Checkout privado incompleto.'
  pkg install -y clang cmake ninja pkg-config
  BUILD_STAGE="$(mktemp -d "${TMPDIR:-$PREFIX/tmp}/jls-native.XXXXXXXX")"
  trap 'rm -rf -- "$BUILD_STAGE"' EXIT
  cmake -S "$SOURCE_DIR" -B "$BUILD_STAGE/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DJLS_BUILD_TESTS=OFF
  cmake --build "$BUILD_STAGE/build" --parallel "${JLS_BUILD_JOBS:-2}"
  python "$SOURCE_DIR/scripts/package_runtime.py" --binary "$BUILD_STAGE/build/jls" --output "$BUILD_STAGE/packages"
  ASSET="jls-termux-arm64.tar.gz"
  python "$SOURCE_DIR/installer/scripts/install_runtime.py" --archive "$BUILD_STAGE/packages/$ASSET" --checksums "$BUILD_STAGE/packages/$ASSET.sha256"
  exit
fi
if [ -f "$SCRIPT_DIR/install_runtime.py" ]; then
  exec python "$SCRIPT_DIR/install_runtime.py" "$@"
fi
# The release ships install.sh beside this entry point; no public source fallback.
[ -f "$SCRIPT_DIR/install.sh" ] || fail 'Baixe tambem install.sh da mesma release com gh release download.'
JLS_PYTHON=python bash "$SCRIPT_DIR/install.sh" "$@"
