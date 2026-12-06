#include "frontend/parser/parser.hpp"
#include "runtime/core/style_length.hpp"
#include "runtime/time/duration.hpp"

#include <stdexcept>
#include "diagnostics/runtime_error.hpp"

//=====================================
// EXPRESSÃO
//=====================================

ASTNode* Parser::expressao()
{
    return atribuicao();
}

//=====================================
// ATRIBUIÇÃO
//=====================================

ASTNode* Parser::atribuicao()
{
    RecursionGuard guard(profundidadeAtribuicao);
    ASTNode* esquerda = pipeline();

    if (aceitar(TokenType::ATRIBUICAO))
    {

        Token op = anterior();
        if (esquerda->tipo != NodeType::IDENTIFIER && esquerda->tipo != NodeType::MEMBER && esquerda->tipo != NodeType::INDEX)
            throw JLRuntimeError(JLErrorCode::SYNTAX, "AssignmentError: destino de atribuicao deve ser variavel, propriedade ou indice.", "assignment");

        ASTNode* direita = atribuicao();

        return criarNo<BinaryNode>(
            op.lexema,
            esquerda,
            direita
        );

    }

    return esquerda;

}

// Pipeline has lower precedence than || and higher than assignment.
// A flat stage list keeps long chains off the recursive interpreter stack.
ASTNode *Parser::pipeline()
{
    ASTNode *input = logicoOu();
    const int inputEndLine = anterior().linha;
    PipelineNode *flow = nullptr;
    int previousPipelineLine = 0;
    int pipelineColumn = 0;
    while (aceitar(TokenType::PIPELINE)) {
        const auto op = anterior();
        if (!flow) flow = criarNo<PipelineNode>(input);
        // Uma operação isolada pode ficar na linha da entrada. Cadeias
        // exigem todos os operadores em linhas próprias, inclusive o primeiro.
        if (!flow->stages.empty() && flow->stages.front().line <= inputEndLine) {
            JLRuntimeError error(JLErrorCode::FLOW_STAGE,
                "PipelineLayoutError: em cadeias, coloque cada '>>' em linha própria, inclusive o primeiro.", "pipeline");
            error.sourceLine = flow->stages.front().line;
            error.sourceColumn = flow->stages.front().column;
            error.sourceIsData = false;
            throw error;
        }
        if (!flow->stages.empty() && op.linhaInicio <= previousPipelineLine) {
            JLRuntimeError error(JLErrorCode::FLOW_STAGE,
                "PipelineLayoutError: use uma etapa '>>' por linha.", "pipeline");
            error.sourceLine = op.linhaInicio;
            error.sourceColumn = op.colunaInicio;
            error.sourceIsData = false;
            throw error;
        }
        if (op.linhaInicio > inputEndLine) {
            if (pipelineColumn && op.colunaInicio != pipelineColumn) {
                JLRuntimeError error(JLErrorCode::FLOW_STAGE,
                    "PipelineAlignmentError: alinhe as etapas '>>' na mesma coluna.", "pipeline");
                error.sourceLine = op.linhaInicio;
                error.sourceColumn = op.colunaInicio;
                error.sourceIsData = false;
                error.hint = "Alinhe este operador à coluna " + std::to_string(pipelineColumn) + ".";
                throw error;
            }
            pipelineColumn = op.colunaInicio;
        }
        auto *target = chamada();
        if (target->tipo != NodeType::IDENTIFIER && target->tipo != NodeType::CALL &&
            target->tipo != NodeType::MEMBER && target->tipo != NodeType::METHOD_CALL &&
            target->tipo != NodeType::FUNCTION_EXPRESSION && target->tipo != NodeType::INDEX)
            throw JLRuntimeError(JLErrorCode::FLOW_STAGE, "PipelineSyntaxError: depois de >> use uma função ou chamada.", "pipeline");
        if (flow->stages.size() >= 4096)
            throw JLRuntimeError(JLErrorCode::FLOW_STAGE, "PipelineLimitError: limite de 4096 etapas excedido.", "pipeline");
        flow->stages.push_back({target, op.linhaInicio, op.colunaInicio});
        previousPipelineLine = op.linhaInicio;
    }
    if (verificar(TokenType::EXTRACT) && !contextoFonteExtracao)
        throw JLRuntimeError(JLErrorCode::SYNTAX, "ExtractSyntaxError: << somente em declarações va { nomes } ou va [nomes]; use <<< para deslocamento de bits.", "extract");
    return flow ? flow : input;
}

//=====================================
// ||
//=====================================

ASTNode* Parser::logicoOu()
{

    ASTNode* node = logicoE();

    while (aceitar(TokenType::OU_LOGICO) || (contextoCondicional && verificar(TokenType::IDENTIFICADOR) && atual().lexema == "ou" && (avancar(), true)))
    {

        Token op = anterior();

        node = criarNo<BinaryNode>(
            op.lexema == "ou" ? "||" : op.lexema,
            node,
            logicoE()
        );

    }

    return node;

}

//=====================================
// &&
//=====================================

ASTNode* Parser::logicoE()
{

    ASTNode* node = igualdade();

    while (aceitar(TokenType::E_LOGICO) || (contextoCondicional && verificar(TokenType::IDENTIFICADOR) && atual().lexema == "e" && (avancar(), true)))
    {

        Token op = anterior();

        node = criarNo<BinaryNode>(
            op.lexema == "e" ? "&&" : op.lexema,
            node,
            igualdade()
        );

    }

    return node;

}

//=====================================
// == !=
//=====================================

ASTNode* Parser::igualdade()
{

    ASTNode* node = comparacao();

    while (
        aceitar(TokenType::IGUAL) ||
        aceitar(TokenType::DIFERENTE)
    )
    {

        Token op = anterior();

        node = criarNo<BinaryNode>(
            op.lexema,
            node,
            comparacao()
        );

    }

    if (verificar(TokenType::QUESTION)) {
        avancar();
        if (!contextoCondicional)
            throw JLRuntimeError(JLErrorCode::SYNTAX, "QuestionSyntaxError: '?' é permitido somente em condições.", "question");
        if (!verificar(TokenType::PARENTESE_FECHA) && !verificar(TokenType::PONTO_VIRGULA) &&
            !verificar(TokenType::E_LOGICO) && !verificar(TokenType::OU_LOGICO) &&
            !(verificar(TokenType::IDENTIFICADOR) && (atual().lexema == "e" || atual().lexema == "ou")))
            throw JLRuntimeError(JLErrorCode::SYNTAX, "QuestionSyntaxError: '?' deve finalizar uma condição; ternário e coalescência não são suportados.", "question");
    }
    return node;

}

//=====================================
// > < >= <=
//=====================================

ASTNode* Parser::comparacao()
{

    ASTNode* node = deslocamento();

    while (

        aceitar(TokenType::MAIOR) ||

        aceitar(TokenType::MENOR) ||

        aceitar(TokenType::MAIOR_IGUAL) ||

        aceitar(TokenType::MENOR_IGUAL)

    )
    {

        Token op = anterior();

        node = criarNo<BinaryNode>(
            op.lexema,
            node,
            deslocamento()
        );

    }

    return node;

}

ASTNode *Parser::deslocamento()
{
    ASTNode *node = termo();
    while (aceitar(TokenType::SHIFT_LEFT) || aceitar(TokenType::SHIFT_RIGHT)) {
        const Token op = anterior();
        node = criarNo<BinaryNode>(op.lexema, node, termo());
    }
    return node;
}

//=====================================
// + -
//=====================================

ASTNode* Parser::termo()
{

    ASTNode* node = fator();

    while (

        aceitar(TokenType::MAIS) ||

        aceitar(TokenType::MENOS)

    )
    {

        Token op = anterior();

        node = criarNo<BinaryNode>(
            op.lexema,
            node,
            fator()
        );

    }

    return node;

}

//=====================================
// * / %
//=====================================

ASTNode* Parser::fator()
{

    ASTNode* node = duracao();

    while (

        aceitar(TokenType::MULTIPLICACAO) ||

        aceitar(TokenType::DIVISAO) ||

        aceitar(TokenType::MODULO)

    )
    {

        Token op = anterior();

        node = criarNo<BinaryNode>(
            op.lexema,
            node,
            duracao()
        );

    }

    return node;

}

//=====================================
// ! -
//=====================================

ASTNode* Parser::unario()
{
    RecursionGuard guard(profundidadeUnaria);
    if(contextual(TokenType::AWAIT) && indice+1<tokens.size() &&
       (tokens[indice+1].tipo==TokenType::IDENTIFICADOR || tokens[indice+1].tipo==TokenType::PARENTESE_ABRE ||
        tokens[indice+1].tipo==TokenType::NUMERO || tokens[indice+1].tipo==TokenType::STRING ||
        tokens[indice+1].tipo==TokenType::TRUE || tokens[indice+1].tipo==TokenType::FALSE ||
        tokens[indice+1].tipo==TokenType::NULL_VALUE || tokens[indice+1].tipo==TokenType::COLCHETE_ABRE ||
        tokens[indice+1].tipo==TokenType::CHAVE_ABRE))
    {avancar();return criarNo<AwaitNode>(unario());}
    if (

        aceitar(TokenType::NEGACAO) ||

        aceitar(TokenType::MENOS)

    )
    {

        Token op = anterior();

        return criarNo<UnaryNode>(
            op.lexema,
            unario()
        );

    }

    return chamada();

}

ASTNode* Parser::duracao()
{
    ASTNode* node = unario();
    if (verificar(TokenType::IDENTIFICADOR) && Duration::unidadeValida(atual().lexema))
    {
        const std::string unidade = avancar().lexema;
        return criarNo<DurationNode>(node, unidade);
    }
    if (verificar(TokenType::IDENTIFICADOR))
    {
        const std::string unit = atual().lexema;
        // Unidades visuais são sufixos sem espaço (`20px`). Um identificador
        // separado, como em `valor * 2 passo++`, inicia a próxima expressão e
        // não pode ser consumido como uma unidade inventada.
        const bool attached = anterior().linha == atual().linha &&
                              atual().coluna == anterior().coluna + static_cast<int>(unit.size());
        StyleUnit parsedUnit;
        if (attached && styleUnit(unit, parsedUnit))
        {
            avancar();
            return criarNo<StyleLengthNode>(node, unit);
        }
        if (attached && node->tipo == NodeType::NUMBER)
            throw std::runtime_error("StyleUnitError: unidade de estilo desconhecida '" + unit + "'. Use uma unidade visual registrada, como px, %, vh, vw, rem, em ou pt.");
    }
    if (verificar(TokenType::MODULO))
    {
        const bool attached = anterior().linha == atual().linha &&
                              atual().coluna == anterior().coluna + 1;
        if (attached)
        {
            avancar();
            return criarNo<StyleLengthNode>(node, "%");
        }
    }

    return node;
}
