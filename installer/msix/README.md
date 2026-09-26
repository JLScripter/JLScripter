# Preparacao MSIX

O manifesto e um template, nao um pacote publicado. Antes de gerar MSIX, o mantenedor deve fornecer identidade e publisher emitidos pela Microsoft/Store, certificado correspondente e assets derivados do logo oficial. Esses valores nao sao inventados nem versionados como segredo.

O pacote pede somente `runFullTrust`, necessario porque `jls.exe` e uma CLI Win32, e registra o alias `jls.exe`. A associacao `.jls` e o menu de contexto ainda devem ser validados com Windows App Certification Kit. Ate essa validacao, o Inno Setup por usuario e o formato oficial funcional.
