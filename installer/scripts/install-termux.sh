#!/data/data/com.termux/files/usr/bin/bash
# Instalador oficial da JLScript para Android/Termux.
set -euo pipefail

REPOSITORY="eohlczinn/JLScript"
PREFIX_DIR="${PREFIX:-/data/data/com.termux/files/usr}"
RUNTIME_DIR="$PREFIX_DIR/opt/jlscript"
BIN_PATH="$PREFIX_DIR/bin/jls"
ASSET="jls-termux-arm64.tar.gz"
ASSET_URL="https://github.com/$REPOSITORY/releases/latest/download/$ASSET"
CHECKSUMS_URL="https://github.com/$REPOSITORY/releases/latest/download/SHA256SUMS.txt"
SOURCE_URL="https://github.com/$REPOSITORY/archive/refs/heads/main.tar.gz"

say() { printf '\033[1;34m[JLS]\033[0m %s\n' "$1"; }
ok() { printf '\033[1;32m[ok]\033[0m %s\n' "$1"; }
fail() { printf '\033[1;31m[erro]\033[0m %s\n' "$1" >&2; exit 1; }
verificar_sha256() {
  local arquivo="$1" esperado
  esperado="$(awk -v file="$ASSET" '$2 == file { print $1; exit }' "$TMP_DIR/SHA256SUMS.txt")"
  [ -n "$esperado" ] || fail "Checksum do pacote nao encontrado na Release."
  if command -v sha256sum >/dev/null 2>&1; then
    printf '%s  %s\n' "$esperado" "$arquivo" | sha256sum --check --status -
  else
    [ "$(shasum -a 256 "$arquivo" | awk '{print $1}')" = "$esperado" ]
  fi || fail "Falha na verificacao SHA-256. O pacote foi descartado."
}

command -v pkg >/dev/null 2>&1 || fail "Este instalador deve ser executado dentro do Termux."
case "$PREFIX_DIR" in *"com.termux/files/usr") ;; *) fail "PREFIX invalido. Abra o Termux oficial e tente novamente." ;; esac

ABI="$(getprop ro.product.cpu.abi 2>/dev/null || uname -m)"
case "$ABI" in
  arm64-v8a|aarch64|arm64) ARCH="arm64" ;;
  armeabi-v7a|armv7l|arm) ARCH="arm" ;;
  *) fail "Arquitetura Android nao suportada: $ABI. A JLScript requer ARM64 ou ARM." ;;
esac

say "Termux detectado em Android ($ARCH)."
say "Atualizando pacotes e dependencias necessarias..."
pkg update -y
pkg install -y curl tar python

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT
mkdir -p "$TMP_DIR/release" "$RUNTIME_DIR"

instalar_runtime() {
  local origem="$1"
  install -Dm755 "$origem/jls" "$BIN_PATH"
  rm -rf "$RUNTIME_DIR/JLS_AI"
  cp -R "$origem/JLS_AI" "$RUNTIME_DIR/JLS_AI"
}

baixar_binario() {
  [ "$ARCH" = "arm64" ] || return 1
  say "Procurando binario ARM64 publicado..."
  curl --fail --location --retry 2 "$ASSET_URL" --output "$TMP_DIR/release.tar.gz" || return 1
  curl --fail --location --retry 2 "$CHECKSUMS_URL" --output "$TMP_DIR/SHA256SUMS.txt" || return 1
  verificar_sha256 "$TMP_DIR/release.tar.gz"
  tar -xzf "$TMP_DIR/release.tar.gz" -C "$TMP_DIR/release"
  [ -f "$TMP_DIR/release/jls" ] && [ -f "$TMP_DIR/release/JLS_AI/main.py" ] || return 1
  instalar_runtime "$TMP_DIR/release"
}

compilar_da_fonte() {
  say "Binario pronto nao encontrado. Compilando JLScript no aparelho..."
  pkg install -y clang cmake make
  curl --fail --location --retry 2 "$SOURCE_URL" --output "$TMP_DIR/source.tar.gz" || fail "Nao foi possivel baixar o codigo-fonte da JLScript."
  tar -xzf "$TMP_DIR/source.tar.gz" -C "$TMP_DIR"
  local fonte
  fonte="$(find "$TMP_DIR" -maxdepth 1 -type d -name 'JLScript-*' | head -n 1)"
  [ -n "$fonte" ] || fail "Pasta do codigo-fonte nao encontrada."
  cmake -S "$fonte" -B "$TMP_DIR/build" -DCMAKE_BUILD_TYPE=Release
  cmake --build "$TMP_DIR/build" --config Release -j"$(nproc 2>/dev/null || echo 2)"
  mkdir -p "$TMP_DIR/runtime"
  cp "$TMP_DIR/build/jls" "$TMP_DIR/runtime/jls"
  cp -R "$fonte/JLS_AI" "$TMP_DIR/runtime/JLS_AI"
  instalar_runtime "$TMP_DIR/runtime"
}

if baixar_binario; then
  ok "Binario ARM64 instalado."
else
  compilar_da_fonte
  ok "JLScript compilada e instalada."
fi

command -v jls >/dev/null 2>&1 || fail "A instalacao terminou, mas o comando jls nao foi encontrado em $PREFIX_DIR/bin."
printf '\n✓ JLScript instalada com sucesso!\n\nVersao:\n'
jls --version
printf '\nProximos passos:\n  jls new MeuProjeto\n  cd MeuProjeto\n  jls run app.jls\n  jls ai\n'
