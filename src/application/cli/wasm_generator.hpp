#pragma once
#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <unordered_map>
#include <cmath>
namespace JlsWasm {
struct Generator {
 std::unordered_map<std::string,std::string> vars;
 std::string expr(ASTNode* n) {
 if(!n) throw std::runtime_error("Expressao ausente");
 switch(n->tipo){
 case NodeType::NUMBER:{double v=static_cast<NumberNode*>(n)->valor; if(!std::isfinite(v)) throw std::runtime_error("Numero nao finito"); std::ostringstream s;s<<std::setprecision(17)<<std::scientific<<v;return s.str();}
 case NodeType::IDENTIFIER:return vars.at(static_cast<IdentifierNode*>(n)->nome);
 case NodeType::UNARY:{auto* u=static_cast<UnaryNode*>(n);if(u->operador!="-"&&u->operador!="+")break;return "("+u->operador+expr(u->expressao)+")";}
 case NodeType::BINARY:{auto* b=static_cast<BinaryNode*>(n);auto op=b->operador;if(op!="+"&&op!="-"&&op!="*"&&op!="/")break;auto a=expr(b->esquerda),c=expr(b->direita);return op=="/"?"divide("+a+","+c+")":"("+a+op+c+")";}
 default:break;
 }throw std::runtime_error("Expressao ainda nao suportada pelo alvo WASM");}
 std::string stmt(ASTNode* n){if(n->tipo==NodeType::VARIABLE){auto* v=static_cast<VariableNode*>(n);auto e=expr(v->valor);if(vars.count(v->nome))throw std::runtime_error("Variavel duplicada");auto id="v"+std::to_string(vars.size());vars.emplace(v->nome,id);return "    double "+id+" = "+e+";\n";}if(n->tipo==NodeType::CALL){auto* c=static_cast<CallNode*>(n);if(c->nome=="mostrar"&&c->argumentos.size()==1&&c->argumentosNomeados.empty())return "    emit("+expr(c->argumentos[0])+");\n";}throw std::runtime_error("Instrucao ainda nao suportada pelo alvo WASM");}
};

// Pure capability check: no code generation or exception-based fallback.
inline bool numericExpr(ASTNode* n, const std::unordered_map<std::string,bool>& vars) {
    if (!n) return false;
    switch(n->tipo) {
    case NodeType::NUMBER: return std::isfinite(static_cast<NumberNode*>(n)->valor);
    case NodeType::IDENTIFIER: return vars.count(static_cast<IdentifierNode*>(n)->nome)!=0;
    case NodeType::UNARY: { auto* u=static_cast<UnaryNode*>(n); return (u->operador=="+"||u->operador=="-") && numericExpr(u->expressao,vars); }
    case NodeType::BINARY: { auto* b=static_cast<BinaryNode*>(n); auto& op=b->operador; return (op=="+"||op=="-"||op=="*"||op=="/") && numericExpr(b->esquerda,vars)&&numericExpr(b->direita,vars); }
    default: return false;
    }
}
inline bool numericProgram(const std::vector<ASTNode*>& nodes) {
    std::unordered_map<std::string,bool> vars;
    for(auto* n:nodes) {
        if(n->tipo==NodeType::VARIABLE) { auto* v=static_cast<VariableNode*>(n); if(vars.count(v->nome)||!numericExpr(v->valor,vars))return false; vars.emplace(v->nome,true); }
        else if(n->tipo==NodeType::CALL) { auto* c=static_cast<CallNode*>(n); if(c->nome!="mostrar"||c->argumentos.size()!=1||!c->argumentosNomeados.empty()||!numericExpr(c->argumentos[0],vars))return false; }
        else return false;
    }
    return true;
}
inline std::string generateNodes(const std::vector<ASTNode*>& nodes) {
    Generator generator;
    std::string out = "extern void emit(double);\nstatic double divide(double a,double b){if(b==0)__builtin_trap();return a/b;}\nvoid jls_run(void){\n";
    for(auto* node:nodes) out += generator.stmt(node);
    return out + "}\n";
}
inline std::string generate(const std::string& source) {
    Lexer lexer(source);
    Parser parser(lexer.analisar());
    return generateNodes(parser.analisar());
}
}
