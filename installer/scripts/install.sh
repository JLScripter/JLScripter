#!/usr/bin/env bash
set -euo pipefail

REPOSITORY="eohlczinn/JLScript"
INSTALL_DIR="${JLS_INSTALL_DIR:-$HOME/.local/share/jlscript}"
BIN_DIR="${JLS_BIN_DIR:-$HOME/.local/bin}"

say() { printf '\033[1;34m[JLS]\033[0m %s\n' "$1"; }
fail() { printf '\033[1;31m[JLS]\033[0m %s\n' "$1" >&2; exit 1; }
verify_sha256() {
  local asset="$1" archive="$2" sums="$3" expected
  expected="$(awk -v file="$asset" '$2 == file { print $1; exit }' "$sums")"
  [ -n "$expected" ] || fail "O checksum de $asset nao esta presente na Release."
  if command -v sha256sum >/dev/null 2>&1; then
    printf '%s  %s\n' "$expected" "$archive" | sha256sum --check --status -
  else
    [ "$(shasum -a 256 "$archive" | awk '{print $1}')" = "$expected" ]
  fi || fail "Falha na verificacao SHA-256 de $asset. O download foi descartado."
}

command -v curl >/dev/null 2>&1 || fail "curl e necessario para instalar a JLScript."
if [ -n "${TERMUX_VERSION:-}" ]; then
  exec curl -fsSL https://jlscript.dev/install-termux.sh | bash
fi
OS="$(uname -s)"; ARCH="$(uname -m)"
case "$ARCH" in x86_64|amd64) ARCH="x64" ;; aarch64|arm64) ARCH="arm64" ;; *) fail "Arquitetura nao suportada: $ARCH" ;; esac
case "$OS" in Linux) PLATFORM="linux-$ARCH" ;; Darwin) PLATFORM="macos-$ARCH" ;; *) fail "Sistema nao suportado: $OS. Use install-termux.sh no Termux." ;; esac

ASSET="jls-$PLATFORM.tar.gz"
URL="https://github.com/$REPOSITORY/releases/latest/download/$ASSET"
TMP_DIR="$(mktemp -d)"; trap 'rm -rf "$TMP_DIR"' EXIT
say "Detectado: $OS ($ARCH)"
say "Baixando $ASSET..."
curl --fail --location --retry 3 "$URL" --output "$TMP_DIR/jls.tar.gz" || fail "O pacote $ASSET ainda nao foi publicado nas Releases."
curl --fail --location --retry 3 "https://github.com/$REPOSITORY/releases/latest/download/SHA256SUMS.txt" --output "$TMP_DIR/SHA256SUMS.txt" || fail "A Release nao possui SHA256SUMS.txt; a instalacao segura foi cancelada."
verify_sha256 "$ASSET" "$TMP_DIR/jls.tar.gz" "$TMP_DIR/SHA256SUMS.txt"
mkdir -p "$INSTALL_DIR" "$BIN_DIR"
tar -xzf "$TMP_DIR/jls.tar.gz" -C "$INSTALL_DIR"
chmod +x "$INSTALL_DIR/jls"
ln -sf "$INSTALL_DIR/jls" "$BIN_DIR/jls"

case ":$PATH:" in
  *":$BIN_DIR:"*) ;;
  *)
    PROFILE="$HOME/.profile"
    [ -f "$HOME/.zshrc" ] && PROFILE="$HOME/.zshrc"
    printf '\n# JLScript\nexport PATH="$HOME/.local/bin:$PATH"\n' >> "$PROFILE"
    say "PATH configurado em $PROFILE. Abra outro terminal ou execute: export PATH=\"$HOME/.local/bin:\$PATH\""
    ;;
esac
say "JLScript instalada com sucesso!"
"$BIN_DIR/jls" version
