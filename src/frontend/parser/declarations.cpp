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
    if(contextual(TokenType::ASYNC) && proximo(TokenType::FUNC))
    {
        avancar();avancar();auto *node=static_cast<FunctionNode *>(funcao());node->asynchronous=true;return node;
    }
    if(contextual(TokenType::TRY) && proximo(TokenType::CHAVE_ABRE))return tryStatement();
    if(contextual(TokenType::THROW))return statement();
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

    if (aceitar(TokenType::VA) || aceitar(TokenType::LET) || aceitar(TokenType::INS))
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
    if (verificar(TokenType::CHAVE_ABRE) || verificar(TokenType::COLCHETE_ABRE))
        return extracao();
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
        TokenType::ATRIBUICAO,
        "Declaração de variável exige '=' entre o nome e o valor. Exemplo: va nome = chat(\"Nome: \").");

    ASTNode *valor = expressao();

    return criarNo<VariableNode>(
        palavra,
        nome.lexema,
        valor);
}

ASTNode *Parser::extracao()
{
    const auto start = avancar();
    const bool object = start.tipo == TokenType::CHAVE_ABRE;
    const auto close = object ? TokenType::CHAVE_FECHA : TokenType::COLCHETE_FECHA;
    std::vector<std::string> names;
    std::unordered_set<std::string> unique;
    if (verificar(close))
        throw JLRuntimeError(JLErrorCode::SYNTAX, "ExtractSyntaxError: extração exige pelo menos um nome.", "extract");
    do {
        const auto name = consumir(TokenType::IDENTIFICADOR, "Extração V1 aceita somente nomes simples, sem aliases ou padrões aninhados.");
        if (!unique.insert(name.lexema).second)
            throw JLRuntimeError(JLErrorCode::FLOW_EXTRACT, "ExtractDuplicateError: nome duplicado na extração: " + name.lexema, "extract");
        names.push_back(name.lexema);
        if (names.size() > 4096)
            throw JLRuntimeError(JLErrorCode::FLOW_EXTRACT, "ExtractLimitError: limite de 4096 nomes excedido.", "extract");
    } while (aceitar(TokenType::VIRGULA));
    consumir(close, "Esperado fechamento do padrão de extração.");
    const int patternEndLine = anterior().linha;
    const auto first = consumir(TokenType::EXTRACT, "Extração exige '<<' antes da fonte. Exemplo: va { nome } << usuario.");
    struct Restore { bool &state; bool previous; ~Restore() { state = previous; } } restore{contextoFonteExtracao, contextoFonteExtracao};
    contextoFonteExtracao = true;
    ASTNode *source = expressao();
    int previousLine = first.linhaInicio;
    int extractColumn = first.linhaInicio > patternEndLine ? first.colunaInicio : 0;
    std::size_t depth = 0;
    while (aceitar(TokenType::EXTRACT)) {
        const auto op = anterior();
        if (first.linhaInicio <= patternEndLine) {
            JLRuntimeError error(JLErrorCode::FLOW_EXTRACT,
                "ExtractLayoutError: em cadeias, coloque cada '<<' em linha própria, inclusive o primeiro.", "extract");
            error.sourceLine = first.linhaInicio;
            error.sourceColumn = first.colunaInicio;
            error.sourceIsData = false;
            throw error;
        }
        if (op.linhaInicio <= previousLine) {
            JLRuntimeError error(JLErrorCode::FLOW_EXTRACT,
                "ExtractLayoutError: use uma etapa '<<' por linha.", "extract");
            error.sourceLine = op.linhaInicio;
            error.sourceColumn = op.colunaInicio;
            error.sourceIsData = false;
            throw error;
        }
        if (extractColumn && op.colunaInicio != extractColumn) {
            JLRuntimeError error(JLErrorCode::FLOW_EXTRACT,
                "ExtractAlignmentError: alinhe as etapas '<<' na mesma coluna.", "extract");
            error.sourceLine = op.linhaInicio;
            error.sourceColumn = op.colunaInicio;
            error.sourceIsData = false;
            error.hint = "Alinhe este operador à coluna " + std::to_string(extractColumn) + ".";
            throw error;
        }
        extractColumn = op.colunaInicio;
        if (++depth > 256)
            throw JLRuntimeError(JLErrorCode::FLOW_EXTRACT, "ExtractLimitError: caminho excede 256 propriedades.", "extract");
        const auto field = consumir(TokenType::IDENTIFICADOR,
            "ExtractSyntaxError: após o segundo << use um nome simples de propriedade.");
        source = criarNo<MemberNode>(source, field.lexema);
        previousLine = op.linhaInicio;
    }
    return criarNo<ExtractNode>(object, std::move(names), source, start.linhaInicio, start.colunaInicio);
}

// ==========================================
// FUNÇÃO
// ==========================================

ASTNode *Parser::funcao()
{
    RecursionGuard guard(profundidadeEstrutural);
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

    ControlContext context(*this, ControlContext::Function);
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
                               "Esperado nome do alias após 'como'.")
                          .lexema;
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

    const bool parenthesized = aceitar(TokenType::PARENTESE_ABRE);
    ImportNode *item = lerItem();
    if (parenthesized) consumir(TokenType::PARENTESE_FECHA, "Esperado ) apos import.");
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
    RecursionGuard guard(profundidadeEstrutural);
    consumir(TokenType::PARENTESE_ABRE,
             "Função anônima deve usar func(parametros) { ... }.");
    std::vector<std::string> parametros;
    std::vector<ASTNode *> valoresPadrao;
    parametrosDaFuncao(parametros, valoresPadrao);
    consumir(TokenType::PARENTESE_FECHA,
             "Esperado ')' após os parâmetros da função anônima.");
    consumir(TokenType::CHAVE_ABRE,
             "Esperado '{' para iniciar a função anônima.");
    ControlContext context(*this, ControlContext::Function);
    std::vector<ASTNode *> comandos;
    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
        comandos.push_back(declaracao());
    consumir(TokenType::CHAVE_FECHA,
             "Esperado '}' para encerrar a função anônima.");
    return criarNo<FunctionExpressionNode>(parametros, criarNo<BlockNode>(comandos), valoresPadrao);
}
// RETORNE
