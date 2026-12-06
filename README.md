





<div align="center">
JLScript
Uma linguagem brasileira. Um ecossistema inteiro.
C++17 · Runtime próprio · JLShell · Desktop · WebAssembly · Universal Build

Versão de referência: 4.2.0 | Arquitetura em evolução: V3 | Repositório privado de desenvolvimento

Site oficial · Portal alternativo · Documentação · Organização GitHub

</div>
Sumário
O que é JLScript?
História e identidade
Visão do ecossistema
Primeiros passos
Sintaxe
Interfaces e estilos
Bibliotecas oficiais
JLShell e comandos
Universal Build Engine
DISC e DIST
Manifesto de aplicativos
Arquitetura do código-fonte
Compilação do núcleo
Distribuição e atualização
JLS Registrer, IA e ferramentas
Segurança e qualidade
Roadmap e independência
Desenvolvimento privado
O que é JLScript?
JLScript é uma linguagem de programação brasileira criada por Lucas Aguiel Santos de Oliveira. O projeto combina uma sintaxe legível, recursos inspirados em linguagens modernas e uma infraestrutura própria de execução, desenvolvimento e distribuição.

Seu objetivo não é somente executar scripts: é oferecer um ambiente em que seja possível desenvolver aplicações, criar ferramentas, automatizar tarefas, construir interfaces e distribuir software com a mesma linguagem.

O núcleo é escrito em C++17. O ecossistema reúne um interpretador, compiladores e geradores de código, bibliotecas nativas, um terminal interativo, um sistema de pacotes e ferramentas de desenvolvimento. A independência de ferramentas externas é uma meta progressiva, não uma característica que se considera concluída por antecipação.

História e identidade
JLScript nasceu da iniciativa de criar uma linguagem própria, com identidade brasileira e liberdade para experimentar novas formas de programar. JavaScript e Python serviram de inspiração para a legibilidade; C++ é a base escolhida para implementar o núcleo, gerenciar recursos e integrar o runtime ao sistema operacional.

O projeto evoluiu de um interpretador para um ecossistema mais amplo, com JLShell, bibliotecas oficiais, ferramentas de análise, distribuição desktop e web, e um motor de build incremental capaz de gerenciar a compilação do próprio código C++.

O nome JLScripter representa o ecossistema e a comunidade de desenvolvimento. A identidade visual privilegia fundos escuros, roxo, vermelho, azul, ciano e interfaces modernas. A experiência desejada combina simplicidade no uso com transparência técnica: mensagens de erro úteis, progresso real e comandos consistentes.

Visão do ecossistema
Desenvolvedor
JLShell e CLI
Extensão VS Code
Frontend JLScript
Runtime e bibliotecas
Compiladores e geradores
Universal Build
Native Build C/C++
DISC Windows
DIST WebAssembly
JLS Registrer e pacotes
UI, API, IA, áudio e automação
Componente	Responsabilidade
JLScript	Linguagem, semântica e execução de programas
JLScripter	Ecossistema e ferramentas de desenvolvimento
JLShell	Terminal interativo e comandos de projeto
JLS Registrer	Registro, gerenciamento e distribuição de pacotes
JLS AI	Integração com modelos e assistência de programação
Universal Build	Seleção e coordenação dos motores de compilação
DISC	Empacotamento de aplicativos Windows
DIST	Distribuição de aplicações web
Extensão VS Code	Sintaxe, edição, diagnósticos, documentação e execução
Primeiros passos
Instalação para usuários
Acesse o site do JLScript e procure a área de downloads.
Instale a distribuição Windows correspondente, caso disponível.
Abra um novo PowerShell e confirme a instalação:
jls version
jls doctor
jls help
No VS Code, procure a extensão JLScript ou instale o pacote VSIX oficial fornecido pelo projeto.
Os endereços acima são os links conhecidos do projeto. A disponibilidade da versão publicada e da extensão não foi verificada neste documento.

Seu primeiro programa
Crie app.jls:

va nome = "JLScript";
mostrar("Olá, " + nome + "!");
Execute:

jls run app.jls
# Forma direta
jls app.jls
# Terminal interativo
jls repl
Sintaxe
JLScript utiliza palavras em português e também oferece aliases em inglês em diferentes partes da linguagem.

Variáveis, valores e funções
va nome = "Lucas";
va idade = 19;
va ativo = true;

func dobro(numero) {
    retorne numero * 2;
}

va resultado = dobro(21);
mostrar(resultado);
O frontend reconhece va, let, ins, tipos como int, float, str, bool, e valores true, false, null.

Condições e loops
if (idade >= 18?) {
    mostrar("Maior de idade");
} senao {
    mostrar("Menor de idade");
}

va contador = 0;
while (contador < 3) {
    mostrar(contador);
    contador = contador + 1;
}
O marcador ? tem uso específico em condições e serve também à proposta de Question Hover na extensão. Não é um substituto genérico de operadores de comparação ou de tratamento de nulos. Existem aliases condicionais como se, senao, e, ou e nao, conforme o contexto reconhecido pelo parser.

Funções curtas
va quadrado = (n) -> n * n;
mostrar(quadrado(5));
Pipeline e extração
Operador	Finalidade
>>	Encadeamento de funções
<<	Extração em declarações estruturadas
>>>	Deslocamento de bits à direita
<<<	Deslocamento de bits à esquerda
->	Função curta
?	Marcador de pergunta em contexto condicional
Uma etapa de pipeline pode ficar na mesma linha. Cadeias com duas ou mais etapas exigem cada operador em sua própria linha, com alinhamento consistente:

func dobrar(n) {
    retorne n * 2;
}

func incrementar(n) {
    retorne n + 1;
}

va simples = 10 >> dobrar();

va composto = 10
    >> dobrar()
    >> incrementar();

mostrar(composto);
A extração utiliza um padrão de declaração, e não uma expressão arbitrária objeto << campo:

va usuario = { nome: "Lucas", idade: 19 };
va { nome, idade } << usuario;
mostrar(nome);
O parser também possui regras de alinhamento para cadeias de extração e valida nomes duplicados. A sintaxe de importação permite uma biblioteca ou uma lista:

import #json
import [#ui, #style]
Os exemplos deste README foram escritos a partir dos contratos e exemplos conhecidos da linguagem. Não substituem a execução de regressões no runtime atualizado.

Interfaces e estilos
A biblioteca #ui permite declarar a estrutura de uma aplicação. #style controla a aparência de seus elementos, classes e estados.

import [#ui, #style]

va app = ui.janela();
va total = 0;

func aumentar() {
    total = total + 1;
    app.texto("total", total);
}

app.ui({
    main(classe="pagina") {
        h1 = "Olá, JLScript"
        p(id="total") = total
        button(id="aumentar", click=aumentar) = "Aumentar"
    }
});

app.style({
    .pagina {
        fundo = "#101010"
        cor = "#FFFFFF"
        padding = 24px
    }
    button {
        fundo = "#7C3AED"
        cor = "#FFFFFF"
        padding = 15px
        hover {
            fundo = "#9333EA"
            escala = 1.02
        }
    }
});

app.abrir();
O ecossistema possui implementações de documentos UI, layout, bitmap, viewport, preview de dispositivos, esquemas de elementos e propriedades, renderização web e efeitos de estilo. A integração WASM inclui geração de UI, callbacks, DOM e expressões reativas no escopo anteriormente validado. Nem todo comando do runtime desktop está disponível no backend web.

Bibliotecas oficiais
O catálogo de módulos é registrado centralmente em official_modules.cpp. A presença de uma biblioteca no catálogo não implica que todos os seus métodos funcionem em todas as plataformas.

Área	Bibliotecas registradas	Finalidade
Interfaces	#ui, #style, #icons, #jlswind, #assets, #motion, #vector	Componentes, estilos, recursos e ferramentas visuais
Sistema	#system, #fs, #env, #process, #watch	Sistema operacional, arquivos, ambiente e processos
Comunicação	#api, #net, #connector, #email, #whatsapp	HTTP, rede e integrações
Dados	#json, #csv, #xml, #database	Dados estruturados e persistência
Utilidades	#calc, #crypto, #compress, #log	Matemática, integridade, compressão e logs
Desenvolvimento	#cli, #test, #thread, #compiler	Terminais, testes, concorrência e criação de linguagens
Inteligência artificial	#ia	Sessões, provedores e modelos
Produção musical	#audio, #fl	Processamento PCM e organização musical
Mobile	#mobile	APIs mobile conforme capacidade disponível
#math e #file são aliases depreciados de #calc e #fs, respectivamente. #compilador é alias de #compiler. O runtime também registra arquivo e time/`tempo` como recursos internos/globais, sem ampliar automaticamente a superfície pública de imports.

O catálogo deste snapshot não registra #build nem #plugins como bibliotecas oficiais. Ambas estão no planejamento de expansão.

Consulte o próprio runtime para descobrir os contratos atuais:

jls libraries
jls symbols
jls docs
jls check app.jls
jls inspect app.jls --ast
JLShell e comandos
JLShell é o ambiente de terminal interativo da linguagem, com gerenciamento de sessões, histórico, temas, diagnósticos e integração com as ferramentas do ecossistema.

jls
jls repl
jls help
jls version
jls doctor
Categoria	Comandos
Execução	run, -r, repl
Compilação	build, compile, verify-bytecode, disc, dist, preview, targets, clean, toolchain list
Qualidade	test, fmt, lint, check, inspect, explain, fix
Documentação	symbols, libraries, docs
Projetos	new, create, init, config
CLI personalizada	cli register, cli list, cli run, cli test, cli inspect
Pacotes	install, uninstall, update, list, search, info, packages, package-info, audit
Ferramentas	icons, wind, wind-css, css-properties, html-elements, fonts, detect, stats, files, grep, hash, json, http
Sistema e IA	dev, self-update, doctor, ai, language, selfhost, help, version
A biblioteca #cli também permite criar aplicações de terminal próprias, registrar comandos, estilizar a saída e testar handlers.

Universal Build Engine
O Universal Build é uma camada de orquestração que identifica o projeto e encaminha a compilação para o backend apropriado: Native, DISC ou DIST. O objetivo é automatizar o trabalho repetitivo sem perder controle sobre as entradas, as saídas e as dependências.

Comandos principais
# Detectar o projeto atual
jls run build
jls -r build

# Selecionar o destino
jls -r build --disc
jls -r build --dist
jls -r build --native

# Selecionar arquivo ou pasta
jls .\app.jls run build --disc
jls .\src\ run build

# Monitorar alterações em primeiro plano
jls -r build auto disc
jls -r build auto dist
jls -r build auto dist --once

# Selecionar vários projetos (processamento sequencial)
jls -r build --project .\App1 --project .\App2

# Consultar estado
jls -r build --status
Desempenho e perfis do Native Build
jls run build --native --strict --parallel 2
jls run build --native --fast-cache
jls run build --native --verify-cache
jls run build --native --debug
jls run build --native --development
jls run build --native --release
--fast-cache reaproveita hashes com base em metadados de arquivos; use o modo padrão ou --verify-cache quando timestamps puderem ter sido preservados artificialmente. Os perfis compartilham a pasta de build atual, então alternar entre eles pode exigir recompilação. --strict rejeita receitas reconhecidas como dependentes do CMake; não prova ausência de toda dependência externa transitiva.

Detecção e compilação automática
Prioriza manifesto de projeto, plano nativo ou entrada explícita.
Reconhece app.jls ou uma única entrada elegível quando não existe manifesto.
Rejeita entradas ambíguas ou caminhos fora da raiz.
Compara conteúdo, configuração, distribuição e identidade do runtime.
Reutiliza saídas válidas quando nada mudou.
Preserva a distribuição anterior durante reconstruções e tenta restaurá-la em caso de falha.
Ignora diretórios de saída, caches e outros caminhos reservados durante a análise de fontes.
No modo auto, aguarda estabilidade do conteúdo antes de compilar; Ctrl+C encerra o monitoramento.
Para DISC e DIST, o cache atual evita a reconstrução de uma distribuição inalterada; quando uma mudança exige build, o backend pode reconstruir toda a saída. Para C/C++, o Native Build trabalha com tarefas e objetos incrementais.

Limites atuais: o watch persistente do backend Native ainda não está disponível; auto --once pode ser usado para uma execução. Processos independentes em segundo plano, gerenciamento de jobs e compilação simultânea de múltiplos projetos ainda fazem parte do roadmap.

DISC e DIST
DISC	DIST
Destino	Windows desktop	Web
Saída padrão	disc/	dist/
Backend recomendado	Runtime Windows x64 empacotado	WebAssembly
Identidade	Manifesto do projeto	Manifesto e metadados web
Distribuição	Executável e recursos necessários	HTML, runtime web, WASM e recursos
Desktop
jls disc app.jls --target windows-x64 --release
# Ou pelo Universal Build
jls -r build --disc
O target windows-x64 utiliza o runtime empacotado e, quando executado na plataforma compatível, não exige um compilador C++ para criar a distribuição. O target windows tradicional possui requisitos diferentes.

WebAssembly
jls toolchain list
jls dist app.jls --target wasm
jls preview --wasm --port 8080
Ou:

jls -r build --dist
jls -r build --dist --pwa
A distribuição WASM possui, no backend atual, index.html, example.wasm, manifest.json e arquivos de suporte gerados pelo motor. O nome dos demais artefatos depende do backend. O preview serve a distribuição local; publicação remota é uma etapa separada.

O Universal Build utiliza WASM para --dist e atualmente aceita apenas o perfil Release nesse backend. DISC aceita Release e Debug, não Development. O target web legado ainda aparece como planejado no Toolchain Manager; isso não contradiz a existência do caminho separado DIST WASM.

Android, Android TV, Linux e plataformas Apple não devem ser anunciados como alvos completos apenas porque são reconhecidos pelo diagnóstico de toolchain.

Manifesto de aplicativos
O Universal Build aceita a seção jlscript de um package.json, além do formato legado jls.project.

{
  "name": "meu-app",
  "version": "1.0.0",
  "description": "Aplicação desenvolvida em JLScript",
  "jlscript": {
    "entry": "app.jls",
    "app": {
      "name": "Meu App",
      "id": "br.jlscripter.meuapp"
    },
    "build": {
      "target": "disc",
      "profile": "release"
    }
  }
}
Campo	Uso
name, version	Identidade do pacote e versão
jlscript.entry	Entrada relativa à raiz
jlscript.app.name	Nome da aplicação
jlscript.app.id	Identificador da aplicação
jlscript.app.icon	Caminho de ícone reconhecido pelo manifesto; integração final depende do backend
jlscript.build.target	disc, dist ou native
jlscript.build.profile	release, debug ou development, conforme backend
jlscript.build.pwa	Ativação de PWA no DIST
O título visual da janela não deve substituir o nome oficial do aplicativo. Para projetos com manifesto, o Universal Build grava jls-app.json com nome, versão e identificador.

Configurações personalizadas não vazias de security e output são rejeitadas pelo snapshot analisado. Permissões efetivas, diretórios de saída configuráveis e recursos de versão/ícone completos são objetivos futuros; não devem ser considerados garantidos pelo simples preenchimento do JSON.

Arquitetura do código-fonte
A fonte de verdade da implementação é src/. O núcleo foi organizado por responsabilidade, evitando concentrar lexer, runtime, compilação e CLI em um único módulo.

src/
├── main.cpp              # Ponto de entrada
├── application/
│   ├── cli/              # Comandos, REPL, roteamento, WASM e preview
│   ├── dev/              # Native Build, Universal Build e Release
│   ├── ai/               # Integração JLS AI
│   └── update/           # Atualizações
├── frontend/
│   ├── lexer/            # Tokens, palavras-chave e operadores
│   ├── parser/           # Declarações, expressões, UI e estilos
│   └── ast/              # Nós da árvore sintática
├── runtime/
│   ├── core/             # Valores, objetos, funções e escopos
│   ├── interpreter/      # Semântica e execução da AST
│   ├── execution/        # Sessões e motor de execução
│   ├── modules/          # Registro e resolução de bibliotecas
│   ├── security/         # Permission Broker
│   └── ...              # Coleções, I/O, HTTP, tempo e concorrência
├── compiler/             # Bytecode e geração C++
├── std/                  # Bibliotecas oficiais e adaptadores
├── tooling/
│   ├── build/            # Manifestos, empacotamento e toolchains
│   ├── language/         # Inspeção, metadados e LDK
│   └── package/          # Pacotes, manifestos e integridade
├── network/              # Cliente e servidor HTTP compartilhados
├── platform/             # Processos e integração com o SO
├── diagnostics/          # Diagnósticos e códigos de erro
└── selfhost/tools/       # Ferramentas escritas em JLScript
Como um programa é processado
O lexer identifica tokens e posições no código. O parser interpreta a gramática e produz a AST, incluindo declarações de UI e Style. O interpretador avalia os nós da árvore por meio do runtime, que fornece valores, escopos, funções, módulos e recursos nativos. Os backends de compilação utilizam representações da linguagem para produzir outros formatos executáveis ou distribuíveis, com suporte variável conforme as construções utilizadas.

Arquivos centrais
Arquivo	Responsabilidade
main.cpp
Entrada do programa
lexer.cpp
Análise léxica
parser.cpp
Entrada do parser
expressions.cpp
Operadores, expressões e pipeline
declarations.cpp
Declarações e extração
interpreter.cpp
Núcleo do interpretador
value.cpp
Representação de valores
scope.hpp
Escopos
official_modules.cpp
Registro oficial de bibliotecas
bytecode_compiler.cpp
Compilação de bytecode
cpp_generator.cpp
Geração C++
jls_cli.cpp
Registro e despacho de comandos
wasm_generator.hpp
Geração de código para WASM
wasm_ui_generator.hpp
Geração UI/Style para WASM
wasm_ui_runtime.hpp
Integração da interface com o runtime web
native_build.hpp
Tarefas de build, cache, dependências e progresso
universal_build.hpp
Detecção, seleção e monitoramento de projetos
universal_manifest.hpp
Contrato do package.json
native_release.hpp
Atualização e distribuição
build_manager.cpp
Build e empacotamento desktop
native_metadata.cpp
Metadados das APIs nativas
source_info.jls
Ferramenta interna escrita na própria linguagem
Leia também README.md para as regras de organização do núcleo.

Compilação do núcleo
Requisitos de desenvolvimento
Para o checkout completo no Windows, utilize uma toolchain C++17 compatível (por exemplo, MSYS2 UCRT64/GCC), Git, CMake e Ninja para o fluxo de configuração inicial legado. Os scripts de distribuição atuais podem exigir Python, Node.js, Inno Setup e ferramentas adicionais. O WASM requer sua toolchain correspondente, diagnosticada pelo CLI.

git clone https://github.com/JLScripter/JLScripter.git
cd JLScripter

cmake -S . -B build -D CMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --parallel 2
.\build\jls.exe version
O clone exige autorização ao repositório privado. As dependências vendorizadas e geradores devem estar presentes conforme a configuração do checkout. Consulte o CMakeLists.txt real para flags e requisitos específicos.

Usar o Native Build
Uma vez que o motor e seu plano compatível estejam preparados, o fluxo incremental pode executar o compilador, o arquivador e o linker diretamente:

jls run build --native --strict --parallel 2
jls run build --native --status
O plano atual ainda deriva do grafo configurado originalmente pelo CMake/Ninja; alterações estruturais incompatíveis exigem atualização ou reimportação. Não execute CMake/Ninja e Native Build simultaneamente na mesma pasta de build. Evite apagar build/ sem necessidade, pois isso invalida os objetos e o cache.

O runtime é construído em C++17. A configuração da extensão C++ deve usar build/compile_commands.json para refletir os includes, macros e flags reais do projeto.

Distribuição e atualização
O Release Engine coordena build, validações e ações de distribuição. A execução abaixo pressupõe o checkout completo e as ferramentas configuradas:

jls run update --runtime --strict
jls run update --installer --strict
jls run update --site --strict
jls run update --installer --site --strict
Para utilizar um executável que já foi compilado e validado:

jls run update --installer --use-built --strict
--use-built não verifica nem recompila fontes modificadas posteriormente; os testes continuam obrigatórios. A ação --install-app deve ser executada por um runner separado quando o destino é o próprio executável instalado em uso. O Windows não permite substituir livremente um executável em execução.

O fluxo de release não publica automaticamente arquivos na internet. A geração e a instalação local foram validadas pelo mantenedor durante a evolução do Build 08, mas a configuração específica do site, instalador e respectivos scripts deve ser conferida no checkout completo.

JLS Registrer, IA e ferramentas
JLS Registrer
O Registrer faz parte da infraestrutura de distribuição e gerenciamento de pacotes. A estrutura integrada ao repositório inclui CLI JavaScript, frontend, servidor, worker e configurações de banco e deploy, conforme a reorganização recente do mantenedor. Consulte a documentação própria em jls-registrer/ para requisitos, configuração e inicialização. Não versionar .env, .dev.vars, bancos locais ou credenciais de deploy.

JLS AI e #ia
O núcleo contém integração com JLS AI, gerenciamento de processos e a biblioteca #ia, que expõe provedores GGUF, Ollama e API, criação de sessões e operações com datasets. O contrato das sessões contempla geração de texto, histórico, instruções de sistema, temperatura, limite de tokens e operações de tokenização para backends compatíveis.

Os modelos e provedores possuem requisitos próprios; a existência do módulo não significa que o runtime já treine ou execute qualquer modelo sem dependências externas.

Áudio e música
As bibliotecas #audio e #fl têm implementações no SRC. O motor de áudio inclui PCM, WAV, filtros, equalização, operações de amplitude e integração com backend de reprodução. A organização musical contempla patterns. VST3 e a biblioteca #plugins permanecem objetivos de desenvolvimento.

Extensão VS Code
A extensão deve acompanhar o catálogo real de símbolos do runtime, fornecer realce de sintaxe, autocomplete, hover, diagnósticos, snippets e execução. Question Hover e JLScopilot fazem parte da direção de evolução do editor; seus recursos devem ser validados na extensão instalada.

Language Development Kit e self-hosting
#compiler e as ferramentas jls language permitem experimentar definições de linguagens e sua execução/inspeção. O diretório src/selfhost/tools/ contém uma ferramenta escrita em JLScript, que representa um primeiro passo em direção ao self-hosting.

jls language --help
jls selfhost status
jls selfhost test
Self-hosting completo significa que a própria linguagem consegue construir seu compilador, e não apenas coordenar um compilador C++ externo.

Segurança e qualidade
O projeto mantém diagnósticos, verificação de integridade, validação de caminhos e um Permission Broker no runtime. O Universal Build utiliza bloqueio de execução, cache por conteúdo e recuperação da distribuição anterior. Essas medidas não equivalem a um sandbox completo de código não confiável.

Antes de executar código ou scripts de terceiros, revise as permissões e o conteúdo. Não armazene senhas, tokens, chaves de API, certificados privados ou bancos de usuários no Git, mesmo em repositório privado.

Verificação de mudanças
jls check app.jls --deep
jls inspect app.jls --tokens --ast
jls fmt --check app.jls
jls test
No checkout de desenvolvimento, execute também as suítes de integração correspondentes ao componente alterado e sincronize os metadados com a extensão. Uma compilação bem-sucedida não comprova a execução correta de todos os backends.

Roadmap e independência
Etapa	Objetivo	Estado de referência
BUILD 01–06	Native Build, cache, linker, perfis, site e release	Base implementada; compilação incremental validada no Windows
BUILD 07	Universal Build, manifesto, detecção e auto build	Implementação presente
BUILD 08	Performance, distribuição e atualização Windows	Evolução entregue e validada pelo mantenedor no fluxo de instalação
BUILD 09	Multi Build avançado, watch e execução em segundo plano	Parcial; múltiplos projetos sequenciais disponíveis
BUILD 10	Biblioteca pública #build	Planejada
BUILD 11	Release Engine avançado, rollback e assinatura	Parcial
BUILD 12	Terminal Engine, jobs, progresso e diagnósticos	Parcial
BUILD 13	Grafo e metadados nativos, sem CMake/Ninja/Python obrigatório	Em evolução
BUILD 14	Backend próprio de código de máquina e self-hosting	Planejado
Independência: o que isso significa?
Execução própria: o JLScript já possui frontend e runtime próprios.
Sistema de build próprio: o Native Build já executa tarefas de compilação e linkedição sem CMake/Ninja na execução do grafo atual.
Bootstrap independente: ainda é necessário gerar e validar o grafo de todos os alvos sem depender da configuração anterior.
Backend próprio: produzir código de máquina ou WASM diretamente, sem depender de compiladores externos, exige trabalho adicional.
Self-hosting: migrar progressivamente componentes do compilador para JLScript e provar que o compilador consegue construir a si mesmo.
Outros objetivos incluem gerenciamento adaptativo de CPU/RAM, caches isolados por perfil, PCH, histórico de build, permissões efetivas por manifesto, atualização automática em segundo plano, melhor suporte mobile e expansão da UI reativa.

Desenvolvimento privado
Este repositório centraliza o desenvolvimento do núcleo e do ecossistema. Os componentes podem possuir seus próprios arquivos de configuração e dependências, mas devem manter compatibilidade com o catálogo público da linguagem.

Regras de contribuição:

Entender a implementação existente antes de modificar.
Preservar contratos públicos e compatibilidade dos comandos.
Reutilizar motores funcionais e objetos compilados compatíveis.
Adicionar testes de regressão para alterações relevantes.
Atualizar documentação, metadados e extensão quando a API mudar.
Diferenciar recursos existentes, testados, experimentais e planejados.
Não publicar o SRC, credenciais ou versões de release sem autorização do mantenedor.
O repositório privado não constitui uma licença de distribuição pública. Os termos de licenciamento e redistribuição devem seguir os arquivos oficiais do projeto e as decisões do titular. Não se presume uma licença open source.

Autor e contato
Lucas Aguiel Santos de Oliveira — criador do JLScript e do ecossistema JLScripter.

GitHub: JLScripter
Site: jlscripter.netlify.app
Documentação: documentacao_JLScripter
<div align="center">
JLScript — ideias grandes, implementações reais.

Desenvolvido no Brasil. Construído para evoluir.

</div>




