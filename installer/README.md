# Distribuicao da JLScript

Esta pasta concentra a cadeia de distribuicao da JLScript. A unica fonte manual da versao e [version.json](version.json). Os nomes de assets, `generated-version.iss`, `release-assets.json`, manifesto e checksums sao gerados por `scripts/Sync-ReleaseMetadata.ps1`.

## Windows

1. Gere `build/jls.exe` com CMake.
2. Execute `powershell -ExecutionPolicy Bypass -File installer/scripts/Build-WindowsInstaller.ps1`.
3. Gere o pacote portátil com `scripts/Build-Portable.ps1` e o SBOM com
   `scripts/Generate-Sbom.ps1 -OutputPath installer/output/SBOM.cdx.json`.
4. Execute `installer/scripts/Sync-ReleaseMetadata.ps1 -RequireWindowsInstaller`
   e `scripts/Verify-Release.ps1` para validar nomes, versões e hashes.

Versão ativa: **4.2.0**, build **146**. Instalador:
`JLScript-4.2.0-windows-x64-setup.exe`; portátil:
`JLScript-4.2.0-windows-x64.zip`. Artefatos de versões antigas não são renomeados.
Metadados e SHA256/SHA512 são gerados a partir dos arquivos reais. MD5 não é gerado.

Gerar arquivos localmente não publica uma release. Publicação, assinatura e
revisão do conteúdo distribuível são etapas separadas: os pacotes locais contêm
o runtime Python da JLS AI e bibliotecas `.jls`. Não publicar fontes privados,
credenciais, sessões ou dados do usuário. Nenhuma publicação é feita por esses scripts.

O instalador por usuario usa `%LOCALAPPDATA%\Programs\JLScript`, organiza CLI/DLLs em `bin/`, bibliotecas em `lib/` e JLS_AI em `tools/`. Ele adiciona somente `bin` ao PATH quando solicitado e registra `JLScript.Source`; abrir edita no Notepad e executar permanece uma acao explicita. Depois de instalar, valide com `scripts/Test-Installation.ps1` e `installer/scripts/Test-Installation.ps1`.

O cliente do Registry fica em `tools/jls-registrer/cli` e
`tools/jls-registrer/shared`. Abra `jls` e digite `jlsr` no prompt do JLShell;
Q/Ctrl+C retornam ao mesmo terminal. O cliente exige Node.js 24+ no PATH,
não incluído no pacote. Backend, bancos, `.env`, credenciais e `node_modules`
não são copiados. A inclusão do cliente não inicia nem hospeda APIs.

Builds locais podem ser nao assinados. Release oficial exige `-CertificateThumbprint ... -RequireSignature`; nenhuma chave privada pertence ao repositorio. O script assina `jls.exe`, empacota, assina o instalador e somente depois regenera hashes. O template MSIX em `installer/msix/` requer identidade real da Store antes de uso.

## Downloads privados: Windows, Linux e Termux

A distribuição preparada é **privada no GitHub**, em `JLScripter/JLScripter`.
Consulte [o guia de instalação multiplataforma](../docs/PRIVATE_DISTRIBUTION.md)
para comandos de login, download, instalação, atualização e publicação.

O cliente comum `scripts/install_runtime.py` usa a API de Releases autenticada,
verifica SHA-256 e o inventário interno, valida o formato/arquitetura do binário
e executa um programa `.jls` antes da ativação. Os wrappers de PowerShell e Bash
reutilizam esse cliente. Tokens vêm de `gh auth login` ou de `GH_TOKEN`/`GITHUB_TOKEN`
no ambiente, sem serem escritos em scripts, URLs, pacotes ou logs.

`install-termux.sh` baixa **somente o pacote Android/Bionic ARM64**. A opção
`--source /checkout-privado` permite build local explícito no aparelho; não há
fallback que baixe o código privado automaticamente.

Linux x64/ARM64 e Termux ARM64 têm jobs de build e teste preparados. Um asset só
entra no manifesto da Release quando foi gerado. Não renomear executáveis Linux
como Termux. UI Win32/WebView2 continua exclusiva do Windows; não há backend GUI
Android/Linux implementado por esta mudança.

## Validação e publicação

O workflow `.github/workflows/release.yml` mantém `publish=false` por padrão.
Ele só publica mediante execução manual em repositório privado, com testes
aprovados, e não sobrescreve uma Release existente. O canal oficial Windows
continua exigindo o certificado de assinatura para publicação.

Preparar o workflow e gerar um ZIP local não significa que os pacotes Linux ou
Termux já estejam disponíveis para download. Execute os jobs, confira os testes
e publique uma nova Release privada antes de distribuir os comandos aos usuários.

## Central de downloads

Veja [downloads/README.md](downloads/README.md). A data de release deve ser atualizada pelo mantenedor na publicacao.
