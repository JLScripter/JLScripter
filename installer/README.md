# Distribuicao da JLScript

Esta pasta concentra a cadeia de distribuicao da JLScript. A unica fonte manual da versao e [version.json](version.json). Os nomes de assets, `generated-version.iss`, `release-assets.json`, manifesto e checksums sao gerados por `scripts/Sync-ReleaseMetadata.ps1`.

## Windows

1. Gere `build/jls.exe` com CMake.
2. Execute `powershell -ExecutionPolicy Bypass -File installer/scripts/Build-WindowsInstaller.ps1`.
3. Publique o instalador, `manifest.json`, `SHA256SUMS.txt`, `SHA512SUMS.txt` e `MD5SUMS.txt` como assets da mesma Release.

O instalador por usuario usa `%LOCALAPPDATA%\Programs\JLScript`, organiza CLI/DLLs em `bin/`, bibliotecas em `lib/` e JLS_AI em `tools/`. Ele adiciona somente `bin` ao PATH quando solicitado e registra `JLScript.Source`; abrir edita no Notepad e executar permanece uma acao explicita. Depois de instalar, valide com `scripts/Test-Installation.ps1` e `installer/scripts/Test-Installation.ps1`.

Builds locais podem ser nao assinados. Release oficial exige `-CertificateThumbprint ... -RequireSignature`; nenhuma chave privada pertence ao repositorio. O script assina `jls.exe`, empacota, assina o instalador e somente depois regenera hashes. O template MSIX em `installer/msix/` requer identidade real da Store antes de uso.

## Linux e macOS

`scripts/install.sh` detecta sistema e arquitetura, baixa o asset correspondente da Release, verifica o SHA-256 publicado e instala em `~/.local/share/jlscript`, com o link `~/.local/bin/jls`.

## Termux

`scripts/install-termux.sh` instala dependencias via `pkg`, verifica o asset `jls-termux-arm64.tar.gz` e usa compilacao local apenas como fallback controlado quando o binario ainda nao existe.

## Plataformas em preparacao

O workflow gera Windows x64, Linux x64, macOS Intel e macOS Apple Silicon. Windows ARM, Linux ARM e Termux ja tem nomes de asset, deteccao no site e instaladores preparados, mas so devem ser marcados como disponiveis depois que builds nativos/cross-compiled forem adicionados ao workflow e publicados em uma Release.
