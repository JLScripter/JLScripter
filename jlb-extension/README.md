# JLScript JLB

Edite manifestos de bibliotecas JLScript com sugestões de módulos e caminhos, validação de aliases, formatação e navegação para os arquivos declarados.

```jlb
imports {
    #ui,
    #json: "dados"
}

JLScript(src="main.jls");
```

O bloco `imports` também aceita referências a outros manifestos por caminho relativo. Use a paleta de comandos para **JLB: Executar manifesto** quando houver exatamente um arquivo `src`. A execução usa o runtime da extensão JLScript Language e abre a tarefa no terminal integrado.

O VS Code precisa da extensão **JLScript Language** para carregar o catálogo oficial. O runtime JLScript é necessário para executar o manifesto.
