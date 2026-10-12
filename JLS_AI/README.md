# JLS AI — motor semântico determinístico

A JLS AI é o suporte local oficial especializado em JLScript. O motor não usa
rede neural, LLM, Ollama nem API externa: toda decisão é reproduzível,
explicável e baseada no runtime, exemplos e diagnósticos reais do projeto.

## Pipeline

```text
mensagem + contexto do editor/terminal
        -> CommandParser + CommandRegistry tratam comandos iniciados por ponto
        -> CodeDetector separa código de linguagem natural
        -> Normalizer normaliza somente o texto natural
        -> LanguageMapper converge português/inglês para semântica neutra
        -> SemanticMapper produz tokens e relações com IDs estáveis
        -> ConversationActDetector separa ato puro de ato + pergunta técnica
        -> ConversationStateManager resolve tarefa, referência e assunto
        -> SemanticRuleEngine avalia regras positivas e negativas
        -> KnowledgeBase seleciona conhecimento JLScript verificado
        -> ResponsePlanner + ResponseComposer montam a resposta sem repetição
        -> ResponseSelfCheck valida idioma, tópico, comandos e proveniência
        -> renderer específico (terminal, texto ou VS Code)
```

Essa ordem é intencional. Uma string ou fragmento como `"oi"`, `'oi` ou
`mostrar("oi")` é protegido antes de a regra de saudação ser avaliada. O motor
também conserva o código atual: depois de `mostrar('oi);`, uma mensagem `'oi`
continua sendo um fragmento de string com possível erro, nunca uma saudação.

## Responsabilidades por pasta

- `language/code_detector.py`: separação de texto/código, strings incompletas,
  blocos, fragmentos e sinais de possível erro.
- `core/semantic.py`: tokens lexicais, tokens semânticos, tópicos, subtópicos e
  relações compostas.
- `core/rule_engine.py`: interpretação declarativa de regras, prioridades,
  contextos positivos/negativos, score e justificativas.
- `core/state.py`: máquina de estados da conversa, entrada pendente, referências,
  expiração, cancelamento e troca de arquivo.
- `core/conversation_act.py`: atos conversacionais declarativos, incluindo
  confirmação, correção, continuação, repetição e troca de assunto.
- `commands/`: parser, registro, roteador e handlers dos comandos de ponto. O
  registro em `data/commands.json` alimenta execução, ajuda e autocomplete.
- `core/settings.py` + `core/features.py`: configurações persistentes, perfis e
  recursos com precedência explícita e a mesma fonte usada pelo terminal C++.
- `language/detector.py` + `language/language_mapper.py`: detecção PT/EN e
  mapeamento para conceitos neutros sem traduzir código JLScript.
- `core/example_selector.py`: índice por tópico/conceito/intenção e prevenção de
  repetição dentro da sessão.
- `core/composer.py`: composição de título, explicação, exemplo, dica, alerta e
  correção; não contém classificação de intenção.
- `integration/renderers.py`: renderizadores independentes para texto/Markdown,
  terminal e contrato estruturado do VS Code.
- `agent/`: acesso autorizado ao workspace, diagnósticos e propostas de correção.
  A IA não grava código silenciosamente.
- `src/application/ai/jlai_renderer.cpp`: experiência real do JLShell/CLI, incluindo spinner,
  digitação progressiva e realce de sintaxe JLScript.

## Dados declarativos e IDs

- `data/tokens.json`: vocabulário semântico. IDs começam com `T`, como
  `T021_ASK_CAUSE` e `T150_TOPIC_FOR`.
- `data/rules.jsonl`: uma regra por linha. IDs começam com `R`, como
  `R001_GREETING`, `R030_DIAGNOSE_TOPIC` e `R901_PENDING_TASK`.
- `data/knowledge.jsonl`: conhecimento com fonte no código ou nos exemplos.
- `data/examples.jsonl`: catálogo validado pelo parser oficial, com ID, conceito,
  nível, intenção, proveniência e validade esperada.
- `data/response_parts.json`: partes reutilizáveis com IDs para variação segura.
- `data/ui.json`: padrões de apresentação independentes do raciocínio.
- `data/commands.json`: IDs, aliases PT/EN, categoria, uso, perfil mínimo e
  handler de cada comando.
- `data/features.json`: recursos, padrões, categorias, perfis mínimos e flags
  experimentais.
- `data/conversation_acts.json`: padrões priorizados dos 14 atos suportados.
- `locales/pt-BR.json` e `locales/en-US.json`: textos de interface e respostas
  localizadas; tokens, regras e conceitos internos continuam neutros.

O catálogo contém pelo menos dez exemplos para cada um destes 17 conceitos:
`va`, `let`, `ins`, `func`, `if`, `else`, `else_if`, `for`, `while`, `switch`,
`case`, `lista`, `objeto`, `import`, `api`, `builtin` e `erro`. A seleção usa os
IDs já vistos na sessão e só reinicia o ciclo depois de esgotar os candidatos.

`intents.json` e os módulos antigos de scoring permanecem apenas durante a
migração para compatibilidade com ferramentas existentes. Novas decisões devem
ser implementadas em `tokens.json` + `rules.jsonl`, sem adicionar cadeias de
`if/else` baseadas em frases completas.

## Estado da conversa

`AIContext` armazena arquivo, código, diagnóstico, tópico/subtópico, última
intenção, tarefa atual, ação pendente, entrada esperada e IDs usados. Exemplos de
estado são `ANALYZING_ERROR`, `FIXING_CODE`, `FORMATTING_CODE`, `EXPLAINING` e
`GENERATING_EXAMPLE`.

Pedidos como “analisa meu erro” criam uma ação pendente que espera código JLS.
O próximo trecho é consumido antes da classificação comum. A tarefa pode ser
cancelada, expira após três mensagens incompatíveis e é limpa quando o arquivo
ativo muda. Referências como “isso” e ações como “como arruma?” reutilizam o
código atual enquanto o contexto ainda é válido.

## Respostas e terminal

`AIResponse` contém texto portátil, seções estruturadas, intenção, tópico,
confiança, regra, exemplo, templates, fontes, sugestões, blocos de código e
atividade visual. O terminal remove cercas Markdown literais e apresenta o
código diretamente, usando o tema do JLShell para destacar tokens da linguagem.

Em terminal interativo, o spinner só aparece se a consulta ultrapassar 100 ms e
a resposta usa digitação progressiva. Pipes, testes e ambientes não interativos
recebem a saída imediatamente.

```powershell
jls config ai-typing on
jls config ai-typing-speed fast
jls config ai-spinner on
jls config ai-emoji on
```

As velocidades aceitas são `fast`, `normal` e `slow`. A variável
`JLS_AI_NO_ANIMATION=1` desativa animações temporariamente sem alterar o arquivo
de configuração.

### Configuração interativa e permissões

Execute `jls config` para abrir o menu nativo. A instalação local recebeu o
executável e `tools/JLS_AI` compatíveis. Para distribuir a outra máquina,
atualize ambos juntos; não basta copiar somente o Python ou somente o `.exe`.
Os subcomandos antigos de configuração continuam disponíveis. Em pipes/CI, o
comando sem argumentos mostra uma lista somente leitura, sem aguardar teclas.

Primeira tela: **Idioma, Cache, Tema, Permissões, Restaurar, Close**. A opção
selecionada recebe `<` à direita. Setas selecionam e Enter abre o submenu.
Restaurar > Restaurar configurações abre outra tela, com **Y/N**, selecionáveis
pelas setas; Enter confirma a escolha. N é o padrão seguro. Tema oferece cores
para modo escuro/claro e modo monocromático; `NO_COLOR` continua respeitado.
Cache permite consultar e limpar somente o histórico/cache local da IA, sem
apagar arquivos de outros programas. Restaurar não limpa cache ou fonte.

Navegação adicional: `/` busca, Escape volta e `q`/Ctrl+C saem. `g`, `p` e `s`
selecionam global, projeto e sessão do menu. A sessão
do menu não é uma autorização persistente nem a sessão de outra janela/REPL.

O mesmo `core/settings.py` atende a TUI e o motor. Global permanece em
`~/.jls/config.txt`; `JLS_CONFIG_PATH` precede `JLS_AI_SETTINGS_PATH`, também no
C++ e no loader da extensão. Projeto usa `.jls/ai/settings.json` (schema 1),
sem segredos. Precedência: override > sessão > projeto > global > padrão.
Aparência/efeitos do renderer nativo são globais nesta etapa.

Leitura de disco por `.open`, `.reload`, `.files` e `.run`, e execução por
`.run`/`.test`, exigem autorização no menu em **Permissões**. O padrão `ask`
bloqueia a ação até uma confirmação explícita. Grants persistentes são
específicos do workspace, não de todo o computador. Projeto/importação não
podem conceder acesso. Nas confirmações Y/N, Enter aceita a opção selecionada;
como a seleção inicial é N, Enter sem mudar a seleção significa **Não**.
Permitir execução **não é sandbox**: um programa confiável pode usar suas
bibliotecas de rede, arquivos e dispositivos; autorize conscientemente.

Salvar usa lock compartilhado Python/C++, merge e substituição atômica, com
erro visível se falhar. Exportação é allowlist, sem tokens/endpoints/permissões,
sem código/conversas e sem sobrescrever arquivos existentes. Importação é
validada integralmente antes de gravar; reset exige confirmação e preserva
opções desconhecidas de outros módulos.

Observação nativa e aplicação automática de correções **continuam pendentes**.
`.watch 1`/`.autofix 1` não ativam serviços inexistentes. Flags antigas não são
tratadas como consentimento. Detalhes e limites:
[`docs/JLS_AI_SETTINGS_STAGE1.md`](../docs/JLS_AI_SETTINGS_STAGE1.md).

Comandos iniciados por ponto são tratados antes da conversa. Eles não exibem o
spinner de consulta, não recebem avatar de resposta da IA e não caem no motor
semântico. Exemplos:

```text
.clear / .limpar
.status / .estado
.language auto|pt-BR|en-US
.diagnostics off|native|ai|both
.profile basic|assisted|advanced|developer
.debug 0|1
.watch code|terminal|errors|tests|files 0|1
.help / .ajuda
```

O `.help` é gerado do mesmo registro usado na execução e no autocomplete. Perfis
controlam os padrões e a visibilidade, mas uma configuração explícita da sessão
continua tendo precedência. Valores booleanos aceitam `1/0`, `on/off` e
`ligar/desligar`.

## Conversa natural

O `ConversationActDetector` distingue mensagens puramente conversacionais de
mensagens combinadas. Assim, depois de explicar funções, `entendi` produz apenas
uma confirmação curta e preserva o contexto; `entendi, mas e retorne?` reconhece
o mesmo ato e continua pelo pipeline técnico para responder sobre `retorne`.

São reconhecidos os atos `ACKNOWLEDGE`, `AGREE`, `DISAGREE`, `CONFIRM`, `DENY`,
`THANK`, `CONTINUE`, `STOP`, `REPEAT`, `CORRECT`, `CLARIFY`, `CHANGE_TOPIC`,
`GREETING` e `GOODBYE`. A memória mantém pilha de contexto, entidades, resumo e
linha do tempo de eventos; `.clear` apaga a conversa ativa e os históricos
persistidos de processos anteriores, sem apagar configurações, conhecimento ou
arquivos conhecidos.

## Execução e depuração

```powershell
jls ai
jls ai "como cria variavel?"
jls ai --debug "mn pq meu for n funciona"
python JLS_AI/main.py --debug
python JLS_AI/main.py --validate
```

O modo `--debug` informa mensagem original/normalizada, detecção de código,
tokens lexicais e semânticos, relações, estado, ação pendente, regras candidatas,
regra vencedora, confiança, IDs de conhecimento, exemplo e templates. Isso é
diagnóstico do motor, não texto improvisado para o usuário final.

## Adicionando suporte novo

1. Confirme a sintaxe ou o comportamento em `src/`, `libs/`, `examples/` ou
   `tests/`.
2. Reutilize um token/tópico existente ou adicione um ID único em
   `data/tokens.json`.
3. Adicione a regra declarativa em `data/rules.jsonl`, incluindo contextos
   negativos quando houver risco de falso positivo.
4. Acrescente conhecimento com fontes reais em `knowledge.jsonl`.
5. Gere exemplos em `tools/build_example_catalog.py` e valide cada snippet com o
   `jls lint` oficial.
6. Cubra a entrada, a sequência conversacional e os falsos positivos nos testes.

## Validação

```powershell
python JLS_AI/tools/build_example_catalog.py
python JLS_AI/tools/validate_data.py
python -m unittest discover -s JLS_AI/tests -p "test_*.py"
jls test
```

O validador verifica JSON/JSONL, IDs, referências entre regras/tokens, tópicos,
fontes, quantidade de exemplos e deriva em relação ao projeto. A suíte executa
matrizes de linguagem informal, falsos positivos, estado multi-turno,
renderizadores, protocolo, performance e os 170 exemplos isoladamente contra o
parser oficial.

## Limites deliberados

- não há geração livre; código vem de conhecimento e exemplos verificáveis;
- o formatador é conservador e ainda não é um pretty-printer baseado em AST;
- quando não existe correção determinística segura, a IA pede `jls lint` e o
  diagnóstico completo em vez de inventar uma solução;
- `ins` é aceito pelo parser atual, mas usa o mesmo armazenamento mutável de
  `va`/`let`; a JLS AI não promete imutabilidade inexistente;
- a ponte VS Code já possui contrato estruturado, mas a extensão ainda precisa
  conectar todos os eventos do editor ao protocolo.
