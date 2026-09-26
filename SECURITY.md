# Politica de seguranca da JLScript

## Versoes suportadas

Apenas a release estavel mais recente recebe correcoes de seguranca. Builds locais, snapshots e artefatos sem assinatura nao sao releases oficiais.

## Como reportar

Nao publique detalhes exploraveis, chaves, tokens, dados pessoais ou provas de conceito destrutivas em uma issue publica. Use o canal privado configurado pelo mantenedor do repositorio. Enquanto nenhum contato privado oficial estiver publicado, abra uma issue sem detalhes tecnicos pedindo um canal privado; nao inventamos um endereco de e-mail.

Inclua versao, plataforma, impacto, passos minimos para reproduzir e SHA-256 do artefato. O projeto confirma o recebimento, classifica a severidade, prepara a correcao e divulga detalhes somente depois que um patch estiver disponivel.

## Limites de confianca

Um runtime oficial nao torna confiavel o programa `.jls` executado. A JLScript nao remove Mark-of-the-Web, nao desativa Defender/SmartScreen, nao instala certificados raiz e nao envia codigo do usuario. Aplicativos produzidos por terceiros devem usar certificado e identidade proprios; a chave oficial assina somente artefatos da JLScript.
