#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <unordered_map>
#include <cmath>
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
 std::string stmt(ASTNode* n){if(n->tipo==NodeType::VARIABLE){auto* v=static_cast<VariableNode*>(n);auto e=expr(v->valor);if(vars.count(v->nome))throw std::runtime_error("Variavel duplicada");auto id="v"+std::to_string(vars.size());vars.emplace(v->nome,id);return "double "+id+"="+e+";\n";}if(n->tipo==NodeType::CALL){auto* c=static_cast<CallNode*>(n);if(c->nome=="mostrar"&&c->argumentos.size()==1&&c->argumentosNomeados.empty())return "emit("+expr(c->argumentos[0])+");\n";}throw std::runtime_error("Instrucao ainda nao suportada pelo alvo WASM");}
};
int main(int argc,char** argv){try{if(argc!=3)throw std::runtime_error("Uso: jls-wasm-compile main.jls output.c");std::ifstream in(argv[1]);if(!in)throw std::runtime_error("Fonte indisponivel");std::ostringstream s;s<<in.rdbuf();Lexer l(s.str());Parser p(l.analisar());Generator g;std::string out="extern void emit(double);\nstatic double divide(double a,double b){if(b==0)__builtin_trap();return a/b;}\nvoid jls_run(void){\n";for(auto* n:p.analisar())out+=g.stmt(n);out+="}\n";std::ofstream f(argv[2]);if(!(f<<out))throw std::runtime_error("Falha ao gravar");return 0;}catch(const std::exception& e){std::cerr<<"WasmError: "<<e.what()<<'\n';return 1;}}
