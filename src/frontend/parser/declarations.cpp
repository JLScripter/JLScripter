#include "frontend/parser/parser.hpp"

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
    if (verificar(TokenType::IDENTIFICADOR))
    {
        const std::string &legado = tokens[indice].lexema;
        if (legado == "importa" || legado == "importe" || legado == "usar" ||
            legado == "apelido" || legado == "class" || legado == "biblioteca")
            throw std::runtime_error("Sintaxe removida: '" + legado +
                                     "'. Use 'import #modulo' e 'import #modulo como alias'.");

        if ((legado == "api" || legado == "lista") &&
            indice + 1 < tokens.size() && tokens[indice + 1].tipo == TokenType::IDENTIFICADOR)
            throw std::runtime_error("Sintaxe removida: declaração tipada com '" + legado +
                                     "'. Declare valores com 'va', 'let' ou 'ins'.");

        if (legado == "info" && proximo(TokenType::CHAVE_ABRE))
            throw std::runtime_error("Sintaxe removida: 'info {}'. Use o manifesto externo jls.json.");
    }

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

    if (aceitar(TokenType::FUNC))
        return funcao();

    if (aceitar(TokenType::IMPORT))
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

    default:
        palavra = "va";
        break;
    }

    Token nome = consumir(
        TokenType::IDENTIFICADOR);

    consumir(
        TokenType::ATRIBUICAO);

    ASTNode *valor = expressao();

    return criarNo<VariableNode>(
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
    BlockNode *bloco = criarNo<BlockNode>(corpo);
    return criarNo<FunctionNode>(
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
    const auto lerItem = [&]() -> ImportNode *
    {
        const bool oficial = aceitar(TokenType::HASH);
        Token nome = oficial
                         ? consumir(TokenType::IDENTIFICADOR, "Esperado nome do módulo oficial após '#'.")
                         : (aceitar(TokenType::STRING)
                                ? anterior()
                                : consumir(TokenType::IDENTIFICADOR, "Esperado nome do módulo."));
        std::string apelido;
        if (aceitar(TokenType::AS))
            apelido = consumir(TokenType::IDENTIFICADOR,
                               "Esperado nome do alias após 'como'.").lexema;
        return criarNo<ImportNode>((oficial ? "#" : "") + nome.lexema, apelido);
    };

    if (aceitar(TokenType::COLCHETE_ABRE))
    {
        std::vector<ImportNode *> imports;
        while (!verificar(TokenType::COLCHETE_FECHA) && !terminou())
        {
            imports.push_back(lerItem());
            if (!aceitar(TokenType::VIRGULA))
                break;
        }
        consumir(TokenType::COLCHETE_FECHA, "Esperado ']' apos lista de imports.");
        aceitar(TokenType::PONTO_VIRGULA);
        return criarNo<ImportListNode>(imports);
    }

    ImportNode *item = lerItem();
    aceitar(TokenType::PONTO_VIRGULA);
    return item;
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
    return criarNo<VariableNode>("objeto", nome.lexema, criarNo<ObjectNode>(propriedades));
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
    return criarNo<FunctionExpressionNode>(parametros, criarNo<BlockNode>(comandos), valoresPadrao);
}
// RETORNE
