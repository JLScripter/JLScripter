#include "parser.hpp"

#include <stdexcept>
#include <unordered_set>

void Parser::parametrosDaFuncao(
    std::vector<std::string> &parametros,
    std::vector<ASTNode *> &valoresPadrao)
{
    bool iniciouPadrao = false;
    std::unordered_set<std::string> nomes;
    if (verificar(TokenType::PARENTESE_FECHA))
        return;
    do
    {
        const Token parametro = consumir(TokenType::IDENTIFICADOR,
                                         "Esperado nome de parâmetro.");
        if (!nomes.insert(parametro.lexema).second)
            throw std::runtime_error("ArgumentError: o parâmetro '" + parametro.lexema + "' foi declarado mais de uma vez.");
        ASTNode *valorPadrao = nullptr;
        if (aceitar(TokenType::ATRIBUICAO))
        {
            iniciouPadrao = true;
            valorPadrao = expressao();
        }
        else if (iniciouPadrao)
            throw std::runtime_error("ArgumentError: parâmetro obrigatório não pode aparecer depois de parâmetro com valor padrão.");
        parametros.push_back(parametro.lexema);
        valoresPadrao.push_back(valorPadrao);
    } while (aceitar(TokenType::VIRGULA));
}

// ==========================================
// DECLARAÇÃO
// ==========================================

ASTNode *Parser::declaracao()
{
    // Forma curta de função: soma(a, b) { ... }
    // Só é declaração quando a chave vem logo após o fechamento dos parâmetros.
    if (verificar(TokenType::IDENTIFICADOR) && proximo(TokenType::PARENTESE_ABRE))
    {
        size_t cursor = indice + 1;
        int profundidade = 0;
        do
        {
            if (tokens[cursor].tipo == TokenType::PARENTESE_ABRE)
                ++profundidade;
            if (tokens[cursor].tipo == TokenType::PARENTESE_FECHA)
                --profundidade;
            ++cursor;
        } while (cursor < tokens.size() && profundidade > 0);
        if (cursor < tokens.size() && tokens[cursor].tipo == TokenType::CHAVE_ABRE)
            return funcao();
    }

    if (aceitar(TokenType::VA))
    {
        ASTNode *node = variavel();
        aceitar(TokenType::PONTO_VIRGULA);
        return node;
    }

    if (aceitar(TokenType::LET))
    {
        ASTNode *node = variavel();
        aceitar(TokenType::PONTO_VIRGULA);
        return node;
    }

    if (aceitar(TokenType::INS))
    {
        ASTNode *node = variavel();
        aceitar(TokenType::PONTO_VIRGULA);
        return node;
    }

    if (aceitar(TokenType::API_TIPO))
    {
        if (verificar(TokenType::IDENTIFICADOR) && proximo(TokenType::CHAVE_ABRE))
            return biblioteca(true);
        if (verificar(TokenType::PARENTESE_ABRE) || verificar(TokenType::PONTO))
        {
            --indice;
            return statement();
        }
        ASTNode *node = variavel();
        aceitar(TokenType::PONTO_VIRGULA);
        return node;
    }

    if (aceitar(TokenType::LISTA))
    {
        ASTNode *node = variavel();
        aceitar(TokenType::PONTO_VIRGULA);
        return node;
    }

    if (aceitar(TokenType::FUNC))
        return funcao();

    if (aceitar(TokenType::IMPORT))
        return importar();

    if (aceitar(TokenType::APELIDO))
        return apelidos();

    if (aceitar(TokenType::INFO))
        return info();

    if (aceitar(TokenType::BIBLIOTECA))
        return biblioteca(false);

    // O bloco de pacote `class Pack {}` utiliza o mesmo runtime de biblioteca.
    if (aceitar(TokenType::CLASS))
        return biblioteca(false);

    if (aceitar(TokenType::USAR))
        return importar();

    if (verificar(TokenType::RETORNE))
        return retornar();

    // Objeto nomeado: configuracao{ porta: 3000 }
    if (verificar(TokenType::IDENTIFICADOR) && proximo(TokenType::CHAVE_ABRE))
        return objetoNomeado();

    return statement();
}

// ==========================================
// VARIÁVEL
// ==========================================

ASTNode *Parser::variavel()
{
    std::string palavra;

    switch (anterior().tipo)
    {
    case TokenType::VA:
        palavra = "va";
        break;

    case TokenType::LET:
        palavra = "let";
        break;

    case TokenType::INS:
        palavra = "ins";
        break;

    case TokenType::API_TIPO:
        palavra = "api";
        break;

    case TokenType::LISTA:
        palavra = "lista";
        break;

    default:
        palavra = "va";
        break;
    }

    Token nome = consumir(
        TokenType::IDENTIFICADOR);

    consumir(
        TokenType::ATRIBUICAO);

    ASTNode *valor = expressao();

    return new VariableNode(
        palavra,
        nome.lexema,
        valor);
}

// ==========================================
// FUNÇÃO
// ==========================================

ASTNode *Parser::funcao()
{
    Token nome = consumir(
        TokenType::IDENTIFICADOR,
        "Esperado nome da função após 'func'. Para função anônima, use func(...){...} como expressão.");

    consumir(
        TokenType::PARENTESE_ABRE,
        "Esperado '(' após o nome da função.");

    std::vector<std::string> parametros;
    std::vector<ASTNode *> valoresPadrao;
    parametrosDaFuncao(parametros, valoresPadrao);

    consumir(
        TokenType::PARENTESE_FECHA,
        "Esperado ')' após os parâmetros da função.");

    consumir(
        TokenType::CHAVE_ABRE,
        "Esperado '{' para iniciar o corpo da função.");

    std::vector<ASTNode *> corpo;

    while (
        !verificar(TokenType::CHAVE_FECHA) &&
        !terminou())
    {
        corpo.push_back(
            declaracao());
    }

    consumir(
        TokenType::CHAVE_FECHA,
        "Esperado '}' para encerrar o corpo da função.");
    BlockNode *bloco = new BlockNode(corpo);
    return new FunctionNode(
        nome.lexema,
        parametros,
        bloco,
        valoresPadrao);
}

// ==========================================
// IMPORT
// ==========================================

ASTNode *Parser::importar()
{
    if (aceitar(TokenType::COLCHETE_ABRE))
    {
        std::vector<ImportNode *> imports;
        while (!verificar(TokenType::COLCHETE_FECHA) && !terminou())
        {
            const bool oficial = aceitar(TokenType::HASH);
            Token nome = oficial
                             ? (aceitar(TokenType::API_TIPO) ? anterior() : consumir(TokenType::IDENTIFICADOR, "Esperado nome da biblioteca."))
                             : (aceitar(TokenType::STRING) ? anterior() : consumir(TokenType::IDENTIFICADOR, "Esperado nome da biblioteca."));
            imports.push_back(new ImportNode((oficial ? "#" : "") + nome.lexema));
            if (!aceitar(TokenType::VIRGULA))
                break;
        }
        consumir(TokenType::COLCHETE_FECHA, "Esperado ']' apos lista de imports.");
        aceitar(TokenType::PONTO_VIRGULA);
        return new ImportListNode(imports);
    }

    const bool comParenteses = aceitar(TokenType::PARENTESE_ABRE);
    const bool oficial = aceitar(TokenType::HASH);
    Token nome = oficial
                     ? (aceitar(TokenType::API_TIPO) ? anterior() : consumir(TokenType::IDENTIFICADOR))
                     : (aceitar(TokenType::STRING)
                            ? anterior()
                            : consumir(TokenType::IDENTIFICADOR));

    if (comParenteses)
        consumir(TokenType::PARENTESE_FECHA, "Esperado ')' apos biblioteca.");
    aceitar(TokenType::PONTO_VIRGULA);

    return new ImportNode(
        (oficial ? "#" : "") + nome.lexema);
}

ASTNode *Parser::apelidos()
{
    consumir(TokenType::COLCHETE_ABRE, "Esperado '[' apos apelido.");
    std::vector<std::pair<std::string, std::string>> itens;
    while (!verificar(TokenType::COLCHETE_FECHA) && !terminou())
    {
        const bool oficial = aceitar(TokenType::HASH);
        Token pacote = oficial
                           ? (aceitar(TokenType::API_TIPO) ? anterior() : consumir(TokenType::IDENTIFICADOR, "Esperado biblioteca no apelido."))
                           : consumir(TokenType::IDENTIFICADOR, "Esperado biblioteca no apelido.");
        consumir(TokenType::ATRIBUICAO, "Esperado '=' no apelido.");
        Token nome = consumir(TokenType::IDENTIFICADOR, "Esperado nome do apelido.");
        itens.push_back({(oficial ? "#" : "") + pacote.lexema, nome.lexema});
        if (!aceitar(TokenType::VIRGULA))
            break;
    }
    consumir(TokenType::COLCHETE_FECHA, "Esperado ']' apos apelidos.");
    aceitar(TokenType::PONTO_VIRGULA);
    return new AliasListNode(itens);
}

ASTNode *Parser::objetoNomeado()
{
    Token nome = consumir(TokenType::IDENTIFICADOR);
    consumir(TokenType::CHAVE_ABRE, "Esperado '{' apos nome do objeto.");
    std::vector<std::pair<std::string, ASTNode *>> propriedades;
    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
    {
        Token chave = consumir(TokenType::IDENTIFICADOR, "Esperado propriedade no objeto.");
        consumir(TokenType::DOIS_PONTOS, "Esperado ':' apos propriedade do objeto.");
        propriedades.push_back({chave.lexema, expressao()});
        if (!aceitar(TokenType::VIRGULA))
            break;
        if (verificar(TokenType::CHAVE_FECHA))
            break;
    }
    consumir(TokenType::CHAVE_FECHA, "Esperado '}' ao final do objeto.");
    aceitar(TokenType::PONTO_VIRGULA);
    return new VariableNode("objeto", nome.lexema, new ObjectNode(propriedades));
}

ASTNode *Parser::info()
{
    consumir(TokenType::CHAVE_ABRE, "Esperado '{' apos info.");
    std::vector<std::pair<std::string, ASTNode *>> propriedades;
    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
    {
        Token chave = consumir(TokenType::IDENTIFICADOR, "Esperado propriedade em info.");
        consumir(TokenType::DOIS_PONTOS, "Esperado ':' em info.");
        propriedades.push_back({chave.lexema, expressao()});
        aceitar(TokenType::VIRGULA);
    }
    consumir(TokenType::CHAVE_FECHA, "Esperado '}' apos info.");
    return new InfoNode(propriedades);
}

ASTNode *Parser::biblioteca(bool api)
{
    Token nome = consumir(TokenType::IDENTIFICADOR, "Esperado nome da biblioteca.");
    consumir(TokenType::CHAVE_ABRE, "Esperado '{' apos nome da biblioteca.");
    std::string baseUrl;
    std::vector<std::pair<std::string, ASTNode *>> headers;
    std::vector<FunctionNode *> funcoes;
    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
    {
        if (api && aceitar(TokenType::BASE))
        {
            Token url = consumir(TokenType::STRING, "Esperado URL apos base.");
            baseUrl = url.lexema;
            aceitar(TokenType::PONTO_VIRGULA);
            continue;
        }
        if (api && aceitar(TokenType::HEADER))
        {
            consumir(TokenType::CHAVE_ABRE, "Esperado '{' apos header.");
            while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
            {
                Token nomeHeader = atual();
                if (aceitar(TokenType::STRING) || aceitar(TokenType::IDENTIFICADOR))
                    nomeHeader = anterior();
                else
                    throw std::runtime_error("Linha " + std::to_string(atual().linha) + ": Esperado nome do header.");
                consumir(TokenType::DOIS_PONTOS, "Esperado ':' no header.");
                headers.push_back({nomeHeader.lexema, expressao()});
                aceitar(TokenType::VIRGULA);
            }
            consumir(TokenType::CHAVE_FECHA, "Esperado '}' apos headers.");
            continue;
        }
        const bool privado = aceitar(TokenType::PRIVADO);
        FunctionNode *funcao = funcaoDeBiblioteca();
        funcao->privado = privado;
        funcoes.push_back(funcao);
    }
    consumir(TokenType::CHAVE_FECHA, "Esperado '}' ao final da biblioteca.");
    return new LibraryNode(nome.lexema, baseUrl, headers, funcoes, api);
}

FunctionNode *Parser::funcaoDeBiblioteca()
{
    Token nome = consumir(TokenType::IDENTIFICADOR, "Esperado nome da funcao da biblioteca.");
    consumir(TokenType::PARENTESE_ABRE, "Esperado '(' apos nome da funcao.");
    std::vector<std::string> parametros;
    std::vector<ASTNode *> valoresPadrao;
    parametrosDaFuncao(parametros, valoresPadrao);
    consumir(TokenType::PARENTESE_FECHA, "Esperado ')' apos parametros.");
    consumir(TokenType::CHAVE_ABRE, "Esperado '{' no corpo da funcao.");
    std::vector<ASTNode *> corpo;
    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
        corpo.push_back(declaracao());
    consumir(TokenType::CHAVE_FECHA, "Esperado '}' no corpo da funcao.");
    return new FunctionNode(nome.lexema, parametros, new BlockNode(corpo), valoresPadrao);
}

ASTNode *Parser::funcaoAnonima()
{
    consumir(TokenType::PARENTESE_ABRE,
             "Função anônima deve usar func(parametros) { ... }.");
    std::vector<std::string> parametros;
    std::vector<ASTNode *> valoresPadrao;
    parametrosDaFuncao(parametros, valoresPadrao);
    consumir(TokenType::PARENTESE_FECHA,
             "Esperado ')' após os parâmetros da função anônima.");
    consumir(TokenType::CHAVE_ABRE,
             "Esperado '{' para iniciar a função anônima.");
    std::vector<ASTNode *> comandos;
    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
        comandos.push_back(declaracao());
    consumir(TokenType::CHAVE_FECHA,
             "Esperado '}' para encerrar a função anônima.");
    return new FunctionExpressionNode(parametros, new BlockNode(comandos), valoresPadrao);
}
// RETORNE
