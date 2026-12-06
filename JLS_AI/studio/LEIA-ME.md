# Studio de referência — JLS AI

Esta interface opcional preserva HTML/CSS/JS e usa a mesma cadeia de modelos do JLShell.
Não há bot offline. A página não precisa estar aberta para usar `jls ai`.

Requer Python 3.10+ e Node.js 18+. Execute `node server.js` nesta pasta, ou use os
BAT fornecidos. O servidor escuta somente em 127.0.0.1:3000; a alternativa usa 3300.
Configure os provedores no `.env` indicado por `jls ai env`. O campo de senha da
aba Conexão continua disponível como credencial temporária do Ollama. Nenhuma chave é distribuída.

Escolha um modelo real do catálogo. Cada envio pede consentimento; anexos `.jls`
não são transmitidos automaticamente. Markdown é renderizado sem HTML executável.
O endpoint `/health` testa apenas o servidor local, não a geração do modelo.

`node --test ../../tests/ai-studio/smoke.test.js` usa processos reais e um servidor de API controlado,
sem consumir a conta do usuário. A documentação e o roteiro de teste remoto real
estão em [JLS_AI_PROVIDERS.md](../../docs/JLS_AI_PROVIDERS.md).
