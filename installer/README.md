# Distribuicao da JLScript

Esta pasta concentra a cadeia de distribuicao da JLScript. A unica fonte manual da versao e [version.json](version.json). Os nomes de assets, `generated-version.iss`, `release-assets.json`, manifesto e checksums sao gerados por `scripts/Sync-ReleaseMetadata.ps1`.

## Windows

1. Gere `build/jls.exe` com CMake.
2. Execute `powershell -ExecutionPolicy Bypass -File installer/scripts/Build-WindowsInstaller.ps1`.
3. Gere o pacote portátil com `scripts/Build-Portable.ps1` e o SBOM com
   `scripts/Generate-Sbom.ps1 -OutputPath installer/output/SBOM.cdx.json`.
4. Execute `installer/scripts/Sync-ReleaseMetadata.ps1 -RequireWindowsInstaller`
   e `scripts/Verify-Release.ps1` para validar nomes, versões e hashes.

Versão ativa: **3.2.0**, build **146**. Instalador:
`JLScript-3.2.0-windows-x64-setup.exe`; portátil:
`JLScript-3.2.0-windows-x64.zip`. Artefatos de versões antigas não são renomeados.
Metadados e SHA256/SHA512 são gerados a partir dos arquivos reais. MD5 não é gerado.

Gerar arquivos localmente não publica uma release. Publicação, assinatura e
revisão do conteúdo distribuível são etapas separadas: os pacotes locais contêm
o runtime Python da JLS AI e bibliotecas `.jls`. Não publicar fontes privados,
credenciais, sessões ou dados do usuário. Nenhuma publicação é feita por esses scripts.

O instalador por usuario usa `%LOCALAPPDATA%\Programs\JLScript`, organiza CLI/DLLs em `bin/`, bibliotecas em `lib/` e JLS_AI em `tools/`. Ele adiciona somente `bin` ao PATH quando solicitado e registra `JLScript.Source`; abrir edita no Notepad e executar permanece uma acao explicita. Depois de instalar, valide com `scripts/Test-Installation.ps1` e `installer/scripts/Test-Installation.ps1`.

Builds locais podem ser nao assinados. Release oficial exige `-CertificateThumbprint ... -RequireSignature`; nenhuma chave privada pertence ao repositorio. O script assina `jls.exe`, empacota, assina o instalador e somente depois regenera hashes. O template MSIX em `installer/msix/` requer identidade real da Store antes de uso.

## Linux e macOS

`installer/scripts/install.sh` detecta sistema e arquitetura, baixa o asset correspondente da Release, verifica o SHA-256 publicado e instala em `~/.local/share/jlscript`, com o link `~/.local/bin/jls`.

## Termux

`installer/scripts/install-termux.sh` instala dependencias via `pkg`, verifica o asset `jls-termux-arm64.tar.gz` e usa compilacao local apenas como fallback controlado quando o binario ainda nao existe. Esse fallback obtém fonte e deve ser revisto antes de distribuir um projeto privado.

## Plataformas em preparacao

O workflow gera Windows x64, Linux x64, macOS Intel e macOS Apple Silicon. Windows ARM, Linux ARM e Termux ja tem nomes de asset, deteccao no site e instaladores preparados, mas so devem ser marcados como disponiveis depois que builds nativos/cross-compiled forem adicionados ao workflow e publicados em uma Release.
