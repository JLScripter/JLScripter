# JLScript 4.2.0 - Branding e assinatura

Backup da pasta installer antes de extrair por cima. Os executaveis antigos nao sao incluidos nem removidos. O manifesto antigo deve ser considerado obsoleto ate o novo build. Os BMPs e ICOs foram derivados das imagens fornecidas, sem redesenhar a marca.

1. `cmake --build build --target jls -j 4` (atualiza recurso de icone do runtime se a dependencia for detectada; caso contrario toque no arquivo .rc gerado e repita).
2. `./installer/scripts/Build-WindowsInstaller.ps1` (gera setup sem assinatura, mantendo o fluxo existente).
3. `./installer/scripts/Sign-WindowsInstaller.ps1 -Mode Development` (copia assinada em output/development, com hashes separados; nao publicar).
4. Para certificado publico: `./installer/scripts/Sign-WindowsInstaller.ps1 -Mode Release -CertificateThumbprint THUMBPRINT` (assina apenas setup, exige verificacao confiavel e timestamp; nao publica).

O fluxo anterior de Build com -CertificateThumbprint depende de scripts/Sign-WindowsRelease.ps1 fora desta pasta e nao foi alterado. O novo script nao assina o runtime interno. Nao execute Sync-ReleaseMetadata para output/release sem conferir todos os requisitos de distribuicao. Nenhuma publicacao automatica foi adicionada. Nao instalar certificado autoassinado como raiz confiavel. Nao compartilhar chave privada. O certificado publico existente foi preservado.

Validacao: arquivos de imagem e ZIP verificados em Linux. PowerShell, Inno Setup e comportamento do instalador nao executados neste ambiente.
