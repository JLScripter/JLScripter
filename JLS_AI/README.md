# JLS AI — APIs e GGUF local

Assistente e Copilot exclusivos do JLScript. Todas as respostas conversacionais são
geradas por modelos, na ordem API principal → segunda API → GGUF local.
Não existe fallback para o chatbot anterior.

```text
jls ai env
jls ai models
jls ai model NOME_DO_MODELO
jls ai
```

Preencha o `.env` pessoal no caminho mostrado por `jls ai env`.
O exemplo público está em [.env.example](.env.example). O login oculto continua
disponível como alternativa para Ollama. Chaves não entram nos pacotes.

No VS Code, execute **JLS AI: Ativar Copilot JLScript nesta sessão**. Autorize
o envio de trechos às APIs configuradas; **Tab** aceita e **Esc** ignora.
Nenhum arquivo é corrigido automaticamente pela geração de uma sugestão.

Consulte [a documentação completa](../docs/JLS_AI_PROVIDERS.md) para configuração,
permissões, execução restrita, Copilot e preparação dos modelos locais.

No JLShell, `jlsai` e `jls ai` abrem a mesma conversa com cores e streaming real.
Há uma autorização curta por sessão, sem sobreposição de spinner ou atraso de
digitação simulado. Dentro da conversa:

```text
/agent                     Ativar/desativar o agente
/exec jls --version        Executar um comando explícito após confirmação
/config                    Ver configurações
/config speed fast         Respostas rápidas (balanced/quality também disponíveis)
/config colors on          Ativar cores (off para desativar)
clear                      Limpar a tela e o scrollback, preservando a conversa
/memory clear              Limpar o contexto da conversa atual
/history clear             Excluir todas as conversas salvas, com confirmação
/cache clear               Liberar o modelo local e invalidar caches dos workers
```

`jls ai agent` abre diretamente o agente; `jls ai exec <programa argumentos>`
executa um comando explícito. O agente propõe uma ação por pedido e mostra o
comando e o diretório antes de pedir confirmação. Não há execução automática
do texto retornado pelo modelo.
