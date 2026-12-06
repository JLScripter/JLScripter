# Revisao 4.2.0

Alteracoes: tag sincronizada; include de versao atualizado; DLLs explicitamente listadas a partir do build original; arquitetura x64 restrita; exclusoes recursivas e limpeza generica removidas; PATH preserva expansao de variaveis; atalhos executam jls diretamente; verificacao de assinatura apos empacotamento; nomes reservados rejeitados na extracao; versao offline respeitada; central de downloads documentada.

Artefatos antigos e logs nao incluidos no ZIP. Metadados anteriores preservados em obsolete/previous-metadata apenas para consulta. Ao sobrepor a pasta original, os arquivos antigos permanecem: arquive-os manualmente antes de gerar a nova release. Nao publique os metadados antigos. A data e build foram preservados; ajuste a data na publicacao. Distribuicao privada mantida. Checksums baixados junto do pacote nao comprovam autoria independentemente; assinatura e canal confiavel continuam necessarios. Nao houve compilacao Windows/Inno Setup nem teste PowerShell neste ambiente. A allowlist pode precisar de novas DLLs do runtime 4.2.0. Remover exclusoes recursivas preserva dados, mas pode deixar arquivos obsoletos em upgrades; teste migracao. Scripts externos ao installer nao foram fornecidos.

Validacao local: sintaxe Python, leitura dos JSON e 8 casos de caminhos (7 rejeitados e 1 permitido) aprovados.
