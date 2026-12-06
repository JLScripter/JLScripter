# JLShell independente

O executável `jlshell` abre um terminal no diretório atual, inclusive fora de projetos JLScript. O compilador `jls` continua sendo um executável opcional. O JLShell procura o runtime em `JLS_EXECUTABLE`, ao lado do terminal e no `PATH`.

## Uso rápido

Abra `jlshell.exe` no Windows e digite `help`. Use `Tab` para completar, `Ctrl+R` para buscar no histórico e `Ctrl+L` para limpar a tela. O prompt acompanha o diretório e mostra a branch do Git quando disponível. `sair` encerra a sessão.

| Comando | Função |
| --- | --- |
| `cd <pasta>`, `pwd` | Alterar e consultar o diretório da sessão |
| `.env NOME "valor"`, `.unset NOME` | Alterar o ambiente da sessão. Os processos filhos recebem as alterações |
| `.which <programa>`, `toolchain detect` | Localizar executáveis e listar as ferramentas detectadas |
| `.project` | Identificar a tecnologia e o diretório do projeto pelos manifestos |
| `.pkg install npm:three`, `.pkg list npm` | Usar o npm do sistema e o lockfile do projeto, com scripts de instalação desativados |
| `.pkg install pip:numpy`, `.pkg list pip` | Usar o pip do ambiente virtual ativo, com instalação restrita a wheels |
| `.alias nome programa argumentos` | Registrar um atalho com argumentos fixos |
| `.start programa argumentos`, `.jobs` | Iniciar e listar processos em segundo plano |
| `.wait 1 [ms]`, `.stop 1` | Aguardar com prazo, recolher o código de saída ou cancelar a tarefa identificada |
| `.theme jls`, `.history`, `.status` | Tema, histórico e tempo/código do último comando |
| `jls <comando>`, `.run <arquivo>`, `repl` | Usar o runtime JLScript instalado |
| `.ai [modo ou pergunta]` | Abrir a JLS AI do runtime, com seus provedores e permissões |
| `.script arquivo.jlsh` | Executar um script autorizado, linha por linha até o primeiro erro |

Comandos externos usam a sintaxe do `cmd.exe` no Windows e do shell `sh` no Unix. Pipes e redirecionamentos são processados pelo host. O prefixo `!` seleciona explicitamente o shell do sistema quando o nome coincide com um comando interno. Tarefas em segundo plano não recebem entrada e descartam saída. Use um programa que grave o próprio log quando precisar acompanhar a execução.

```powershell
.\jlshell.exe --version
.\jlshell.exe -c "git --version"
.\jlshell.exe --profile .\jlshell.profile --script .\build.jlsh
```

O perfil aceita diretivas `theme`, `history` e `alias`. Um perfil passado explicitamente pode ser usado por qualquer projeto. O terminal mantém o histórico no caminho compartilhado do JLShell, com o filtro de credenciais existente. `JLS_HISTORY_PATH` permite escolher outro arquivo.

No JLShell independente, `jls install npm:pacote` e `jls install pip:pacote` também usam esses adaptadores. Para fixar versões, use `npm:pacote@1.2.3` ou `pip:pacote==1.2.3`. Dependências, integridade e cache seguem as regras do gerenciador de cada ecossistema.

## Windows

O ZIP portátil contém `jlshell.exe`, um perfil, a licença e o instalador por usuário. Extraia e execute diretamente, ou execute `Install-JLShell.ps1` para instalar em `%LOCALAPPDATA%\Programs\JLShell\bin`. A opção explícita `-AddToPath` adiciona só a pasta do JLShell ao PATH do usuário. `Install-JLShell.ps1 -Action Uninstall` remove o executável registrado e a entrada do PATH que o instalador adicionou. O instalador valida a soma SHA-256 do executável antes da cópia. A distribuição local não possui assinatura Authenticode.

No VS Code com **JLScript Tools**, escolha o perfil **JLShell Independente** ou abra **JLScript: Abrir JLShell Independente**. Para a versão portátil, indique o caminho completo em `jlscript.shellPath`. O perfil **JLShell**, com a execução persistente de arquivos `.jls` e a ponte do editor, continua disponível separadamente.

## Compilação

```sh
cmake -S . -B build-shell -DJLS_SHELL_ONLY=ON
cmake --build build-shell
ctest --test-dir build-shell --output-on-failure
```

O alvo usa o editor compartilhado, o backend de console, o histórico, os temas e o executor de processos já usados pelo JLShell. A compilação independente não precisa das bibliotecas do compilador ou dos renderizadores UI/WASM. Linux e Termux precisam de validação em seus próprios ambientes.

## Limites desta entrega

O terminal delega ferramentas de compilação, pacotes JLScript e a JLS AI ao software instalado. `toolchain list` e `toolchain detect` verificam ferramentas locais. A instalação automática de toolchains, o gerenciador universal com lockfile entre ecossistemas e o carregamento de extensões por manifesto ficam pendentes.
