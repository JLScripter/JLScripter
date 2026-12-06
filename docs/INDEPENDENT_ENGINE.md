# JLScript Independent Engine

A receita C++ usa o executor do Universal Build 08 para localizar fontes, agendar tarefas, ler depfiles do GCC, reutilizar objetos e publicar os executáveis. No Windows x64, a receita atende aos alvos `jls`, `jlshell` e `jls_sqlite`. O catálogo de completions versionado permite gerar o executável sem Node.js.

## Preparação no Windows

Use um `jls.exe` que já inclua o Independent Engine, com suas DLLs, como executável de bootstrap. O bootstrap deve estar fora de `build-native/` do checkout que ele vai compilar. Instale MSYS2 UCRT64 com GCC, binutils, OpenSSL, libarchive, zlib e libcurl. O projeto usa SQLite e o SDK WebView2 versionados em `third_party/`.

```powershell
$env:JLS_NATIVE_TOOLCHAIN = 'C:\msys64\ucrt64\bin'

jls -r build --independent --all --parallel auto
jls -r build --independent --target jls --status
jls -r build --independent --target jlshell --profile debug
jls .\src\ run build --independent --target jls
```

Se o checkout tiver um plano importado, `jls run build` continua aproveitando o plano e os artefatos existentes. Em um checkout sem plano, a CLI seleciona a receita pelo conjunto de arquivos oficiais. No Windows, `--all`, `--target jlshell`, `--target jls_sqlite` e monitoramento contínuo escolhem a receita C++ quando ela está disponível. Passe `--independent` para selecioná-la explicitamente.

Os artefatos da receita ficam em `build-native/release/`, `build-native/debug/` ou `build-native/development/`. Use `--parallel auto` para limitar os processos pela CPU e RAM disponível. O estado, os diagnósticos de cada tarefa e os caches ficam em `.jls-native/` dentro de cada perfil. O link publica o PE após o linker terminar e mantém a versão anterior se falhar. As regras da receita podem produzir objetos incompatíveis com os de um plano importado, por isso as duas saídas têm diretórios próprios.

`jls run build auto --independent --target jls` monitora as fontes. No Windows, adicione `--background` para iniciar um build único e obter o PID e o caminho do log. Quando combinar com `auto`, indique `--once`.

## API nativa

```jls
import #build

va projeto = build.detectar("./")
projeto.configurar({alvo: "jlshell", paralelo: "auto", incremental: true, cache: true})
projeto.ao("progresso", func(dados) {
    mostrar(dados.percentual)
})
va resultado = projeto.compilar()
mostrar(resultado.sucesso)
```

Os equivalentes em inglês são `detect`, `configure`, `on("progress", ...)` e `compile`. A API detecta a raiz do checkout oficial na etapa atual. O resultado registra `sucesso/success` e `codigo/code`. O evento inclui `percentual/percentage`, `operacao` e `tarefa`.

## Aplicações e distribuição

`jls -r build --disc` e `jls -r build --dist` continuam usando os backends existentes do Universal Build. A seção `jlscript` do `package.json` configura a entrada, o identificador, o ícone declarado e o perfil. A distribuição acrescenta nome, versão, descrição, autor, entrada, plataforma e perfil ao arquivo `jls-app.json`. A plataforma opcional em `jlscript.platform` é `windows-x64` para DISC ou `wasm` para DIST. Um bloco `security` com permissões personalizadas continua sendo rejeitado enquanto o runtime empacotado não puder aplicá-las.

A receita nativa Windows precisa de GCC e binutils. A receita CMake continua atendendo às outras plataformas, à construção inicial de um bootstrap e aos alvos internos de teste. DIST WebAssembly requer Clang e wasm-ld. As rotinas legadas de importação e distribuição ainda usam as ferramentas Python correspondentes. O instalador Windows existente usa Inno Setup. Self-hosting continua experimental.

```powershell
.\installer\scripts\Build-WindowsInstaller.ps1 -BuildDirectory .\build-native\release
```

O instalador usa a mesma lista de DLLs que as receitas C++ e CMake.

## Teste de regressão

```powershell
python tests/native_build/test_independent.py .\build\jls.exe
```

O teste cria um checkout temporário, compila um JLShell real e verifica binário, execução, cache, mudança de cabeçalho, adição e remoção de fonte e recuperação após erro. O Python executa o teste, enquanto a compilação é feita pela receita C++.
