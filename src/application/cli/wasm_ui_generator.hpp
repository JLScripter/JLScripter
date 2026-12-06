#pragma once
// Browser AOT subset. Control flow and variable slots are compiled to WASM;
// dynamic values and browser capabilities are represented by bounded host handles.
#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"
#include "std/ui/ui_schema.hpp"
#include "std/universal/visual.hpp"
#include "std/ui/ui_dist_format.hpp"
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <memory>
#include <sstream>
#include <iomanip>
#include <cmath>
#include <locale>
#include <algorithm>

namespace JlsWasmUI {
namespace fs = std::filesystem;
[[noreturn]] inline void fail(const std::string& message) { throw std::runtime_error("WASM UI: " + message); }
inline std::string literal(const std::string& value) {
    // C octal escapes avoid source-encoding and injection problems.
    std::ostringstream out; out << '"';
    for (unsigned char c : value) out << '\\' << std::oct << std::setw(3) << std::setfill('0') << unsigned(c);
    out << '"'; return out.str();
}
inline std::string stringExpr(const std::string& value) { return "hs("+literal(value)+", "+std::to_string(value.size())+")"; }
inline std::string identifier(ASTNode* node) {
    if (!node || node->tipo != NodeType::IDENTIFIER) fail("esperado identificador");
    return static_cast<IdentifierNode*>(node)->nome;
}
inline std::string textLiteral(ASTNode* node) {
    if (!node) fail("texto ausente");
    if (node->tipo == NodeType::STRING) return static_cast<StringNode*>(node)->valor;
    if (node->tipo == NodeType::COLOR) return static_cast<ColorNode*>(node)->valor;
    fail("esperado texto literal");
}
struct Program {
    std::vector<std::unique_ptr<Parser>> parsers;
    std::vector<ASTNode*> nodes;
    std::map<std::string,std::string> modules;
    std::set<fs::path> active, done;
    fs::path root;
    size_t bytes=0;
    void module(std::string name, std::string alias) {
        if (!name.empty() && name.front()=='#') name.erase(0,1);
        if (name!="ui" && name!="style" && name!="jlswind" && name!="icons" && name!="json") fail("biblioteca ainda nao suportada: #"+name);
        if (alias.empty()) alias=name;
        auto result=modules.emplace(alias,name);
        if (!result.second && result.first->second!=name) fail("alias em conflito: "+alias);
    }
    void load(const fs::path& input) {
        auto path=fs::canonical(input);
        auto relative=path.lexically_relative(root);
        if (relative.empty() || *relative.begin()==".." || path.extension()!=".jls" || !fs::is_regular_file(path)) fail("import fora do projeto ou invalido");
        if (active.count(path)) fail("ciclo de imports");
        if (done.count(path)) return;
        if (done.size()+active.size()>=128 || active.size()>=32 || fs::file_size(path)>1024*1024) fail("limite de fontes excedido");
        bytes+=static_cast<size_t>(fs::file_size(path)); if(bytes>4*1024*1024) fail("limite total de fontes excedido");
        active.insert(path);
        std::ifstream in(path,std::ios::binary); if(!in) fail("fonte indisponivel");
        Lexer lexer(std::string(std::istreambuf_iterator<char>(in),{}));
        auto parser=std::make_unique<Parser>(lexer.analisar());
        auto tree=parser->analisar(); parsers.push_back(std::move(parser));
        auto import=[&](ImportNode* item){
            if (!item->pacote.empty() && item->pacote.front()=='#') module(item->pacote,item->apelido);
            else { if(!item->apelido.empty()) fail("alias de fonte nao suportado"); if(fs::u8path(item->pacote).is_absolute()) fail("import absoluto"); load(path.parent_path()/fs::u8path(item->pacote)); }
        };
        for(auto* n:tree) {
            if(n->tipo==NodeType::IMPORT) import(static_cast<ImportNode*>(n));
            else if(n->tipo==NodeType::IMPORT_LIST) for(auto* item:static_cast<ImportListNode*>(n)->imports) import(item);
            else nodes.push_back(n);
        }
        active.erase(path); done.insert(path);
    }
};
struct Output { std::string code, css; bool ui=false; };
class Generator {
    Program& program;
    std::map<std::string,std::string> globals, locals;
    std::map<std::string,FunctionNode*> functions;
    std::map<std::string,int> functionIds;
    std::set<std::string> constants;
    std::string app, css, bindings;
    int next=0, bindingCount=0, loopDepth=0;
    bool inside=false, hasUI=false, wind=false;
    std::string temp() {return "t"+std::to_string(next++);}
    std::string var(const std::string& name) {
        auto it=locals.find(name); if(it!=locals.end()) return it->second;
        auto g=globals.find(name); if(g!=globals.end()) return g->second;
        fail("variavel desconhecida: "+name);
    }
    bool isModule(ASTNode* n,const std::string& module) { if(n->tipo!=NodeType::IDENTIFIER)return false; auto it=program.modules.find(identifier(n)); return it!=program.modules.end()&&it->second==module; }
    bool appMethod(ASTNode* n) { return n->tipo==NodeType::IDENTIFIER && !app.empty() && identifier(n)==app; }
    static std::string args(const std::vector<std::string>& values) {std::string out; for(auto& v:values){if(!out.empty())out+=", ";out+=v;}return out;}
    std::string call(const std::string& name,const std::vector<ASTNode*>& nodes) {
        // Sequence evaluation left-to-right (C argument order is unspecified).
        std::string out="({ "; std::vector<std::string> values;
        for(auto* n:nodes){auto t=temp();out+="int "+t+" = "+expr(n)+"; ";values.push_back(t);}
        return out+name+"("+args(values)+"); })";
    }
    int callback(ASTNode* n,int arityMax=1) {
        auto name=identifier(n); auto it=functions.find(name);
        if(it==functions.end() || it->second->parametros.size()>static_cast<size_t>(arityMax)) fail("callback invalido: "+name);
        return functionIds.at(name);
    }
    std::string expr(ASTNode* n) {
        if(!n) return "0";
        switch(n->tipo) {
        case NodeType::NUMBER: {double v=static_cast<NumberNode*>(n)->valor; if(!std::isfinite(v))fail("numero invalido");std::ostringstream s;s.imbue(std::locale::classic());s<<std::scientific<<std::setprecision(17)<<v;return "hn("+s.str()+")";}
        case NodeType::STRING: case NodeType::COLOR: return stringExpr(textLiteral(n));
        case NodeType::NULL_NODE:return "0";
        case NodeType::BOOLEAN:return static_cast<BooleanNode*>(n)->valor?"hb(1)":"hb(0)";
        case NodeType::IDENTIFIER:return var(identifier(n));
        case NodeType::LIST: {auto t=temp();std::string out="({ int "+t+"=ha(); ";for(auto* v:static_cast<ListNode*>(n)->elementos)out+="hap("+t+", "+expr(v)+"); ";return out+t+"; })";}
        case NodeType::OBJECT: {auto t=temp();std::string out="({ int "+t+"=ho(); ";for(auto& v:static_cast<ObjectNode*>(n)->propriedades)out+="hset("+t+", "+stringExpr(v.first)+", "+expr(v.second)+"); ";return out+t+"; })";}
        case NodeType::MEMBER: {auto* m=static_cast<MemberNode*>(n);return "hget("+expr(m->objeto)+", "+stringExpr(m->nome)+")";}
        case NodeType::INDEX: {auto* i=static_cast<IndexNode*>(n);return call("hget",{i->objeto,i->indice});}
        case NodeType::UNARY: {auto* u=static_cast<UnaryNode*>(n);if(u->operador=="!")return "hb(!truth("+expr(u->expressao)+"))"; if(u->operador=="+")return expr(u->expressao);if(u->operador=="-")return "hn(-num("+expr(u->expressao)+"))";break;}
        case NodeType::BINARY: {
            auto* b=static_cast<BinaryNode*>(n);auto op=b->operador;
            if(op=="=") {if(b->esquerda->tipo==NodeType::MEMBER || b->esquerda->tipo==NodeType::INDEX) {
                auto a=temp(), k=temp(), v=temp();
                auto* target=b->esquerda;
                auto receiver=target->tipo==NodeType::MEMBER?expr(static_cast<MemberNode*>(target)->objeto):expr(static_cast<IndexNode*>(target)->objeto);
                auto key=target->tipo==NodeType::MEMBER?stringExpr(static_cast<MemberNode*>(target)->nome):expr(static_cast<IndexNode*>(target)->indice);
                return "({ int "+a+" = "+receiver+"; int "+k+" = "+key+"; int "+v+" = "+expr(b->direita)+"; hassign("+a+", "+k+", "+v+", "+(target->tipo==NodeType::MEMBER?"1":"0")+"); })";
            } if(b->esquerda->tipo!=NodeType::IDENTIFIER)fail("destino invalido de atribuicao");auto name=identifier(b->esquerda);if(!locals.count(name)&&constants.count(name))fail("constante: "+name);return "("+var(name)+" = "+expr(b->direita)+")";}
            if(op=="&&"||op=="e"||op=="and")return "hb(truth("+expr(b->esquerda)+") && truth("+expr(b->direita)+"))";
            if(op=="||"||op=="ou"||op=="or")return "hb(truth("+expr(b->esquerda)+") || truth("+expr(b->direita)+"))";
            static const std::map<std::string,int> ops={{"+",0},{"-",1},{"*",2},{"/",3},{"%",4},{"==",5},{"!=",6},{"<",7},{"<=",8},{">",9},{">=",10}};
            if(!ops.count(op))fail("operador nao suportado: "+op);
            auto a=temp(),c=temp();return "({ int "+a+" = "+expr(b->esquerda)+"; int "+c+" = "+expr(b->direita)+"; bin("+std::to_string(ops.at(op))+", "+a+", "+c+"); })";
        }
        case NodeType::CALL: {
            auto* c=static_cast<CallNode*>(n);if(!c->argumentosNomeados.empty())fail("argumentos nomeados nao suportados");
            if(c->nome=="mostrar"&&c->argumentos.size()==1)return call("show",c->argumentos);
            if(c->nome=="str"&&c->argumentos.size()==1)return call("hstr",c->argumentos);
            if((c->nome=="float"||c->nome=="int")&&c->argumentos.size()==1)return call(c->nome=="int"?"hint":"hfloat",c->argumentos);
            auto f=functions.find(c->nome);if(f!=functions.end()&&f->second->parametros.size()==c->argumentos.size())return call("f"+std::to_string(functionIds.at(c->nome)),c->argumentos);
            fail("funcao inexistente ou aridade nao suportada: "+c->nome);
        }
        case NodeType::METHOD_CALL: {
            auto* m=static_cast<MethodCallNode*>(n);if(!m->argumentosNomeados.empty())fail("argumentos nomeados nao suportados");
            auto& a=m->argumentos; auto name=m->metodo;
            if(appMethod(m->objeto)) {
                if(name=="text"||name=="texto") {if(a.size()==2)return call("dom_text",a);}
                if(name=="value"||name=="valor") {if(a.size()==1)return call("dom_value",a);if(a.size()==2)return call("dom_set_value",a);}
                if((name=="atributo"||name=="setAttribute")&&a.size()==3)return call("dom_set_attr",a);
                if((name=="atualizar"||name=="update")&&a.empty())return "0";
                if(name=="store"&&a.size()==2)return call("store",a);
                if(name=="load"&&a.size()==1)return call("load",a);
                if(name=="route"&&a.size()==2)return call("route",a);
                if(name=="navigate"&&a.size()==1)return call("navigate",a);
                if(name=="request"&&a.size()==4)return "web_request("+expr(a[0])+", "+expr(a[1])+", "+std::to_string(callback(a[2]))+", "+std::to_string(callback(a[3]))+")";
                if(name=="removeStore"&&a.size()==1)return call("remove_store",a);
                if(name=="fetch"&&a.size()==3)return "web_fetch("+expr(a[0])+", "+std::to_string(callback(a[1]))+", "+std::to_string(callback(a[2]))+")";
            }
            if(isModule(m->objeto,"json")&&a.size()==1) {
                if(name=="parsear"||name=="parse")return call("json_parse",a);
                if(name=="stringificar"||name=="stringify")return call("json_string",a);
            }
            fail("metodo nao suportado: "+name);
        }
        default:break;
        }
        fail("expressao nao suportada (AST "+std::to_string(static_cast<int>(n->tipo))+")");
    }
    bool reactive(ASTNode* n) {
        if(!n) return false;
        switch(n->tipo) {
        case NodeType::IDENTIFIER: return globals.count(identifier(n)) && !locals.count(identifier(n));
        case NodeType::STRING: case NodeType::NUMBER: case NodeType::BOOLEAN: case NodeType::NULL_NODE: return true;
        case NodeType::MEMBER: return reactive(static_cast<MemberNode*>(n)->objeto);
        case NodeType::INDEX: {auto* i=static_cast<IndexNode*>(n);return reactive(i->objeto)&&reactive(i->indice);}
        case NodeType::BINARY: {auto* b=static_cast<BinaryNode*>(n);return b->operador!="="&&reactive(b->esquerda)&&reactive(b->direita);}
        default: return false;
        }
    }
    std::string uiNode(UIElementNode* node,const std::string& parent,const std::string& indent) {
        const auto& def=UIElements::require(node->elementType); auto tag=UIElements::webTagName(node->elementType);
        static const std::set<std::string> allowed={"main","section","article","header","footer","nav","aside","div","span","p","h1","h2","h3","h4","h5","h6","button","input","textarea","label","select","option","ul","ol","li","pre","code","strong","em","hr","img","form","small","br","a"};
        if(!allowed.count(tag))fail("elemento web ainda nao suportado: "+node->elementType);
        auto id=temp();std::string out=indent+"int "+id+" = dom_node("+parent+", "+stringExpr(tag)+");\n";
        auto attr=[&](const std::string& name,const std::string& value){out+=indent+"dom_attr("+id+", "+stringExpr(name)+", "+value+");\n";};
        if(node->elementType=="row"||node->elementType=="column"||node->elementType=="stack"||node->elementType=="card")attr("data-jls-layout",stringExpr(node->elementType));
        if(tag=="button")attr("type",stringExpr("button"));
        if(node->elementType=="checkbox"||node->elementType=="radio"||node->elementType=="switch")attr("type",stringExpr(node->elementType=="radio"?"radio":"checkbox"));
        if(node->elementType=="icon") {
            std::string name, color="#a78bfa";for(auto& a:node->attributes){if(a.name=="name")name=textLiteral(a.value);if(a.name=="color")color=textLiteral(a.value);}
            attr("src",stringExpr(jls::universal::svgData(jls::universal::iconSvg(name,color))));attr("alt",stringExpr(""));attr("width",stringExpr("24"));attr("height",stringExpr("24"));
        }
        static const std::set<std::string> attrs={"id","class","title","placeholder","type","value","name","disabled","hidden","checked","selected","required","multiple","readOnly","tabIndex","ariaLabel","ariaDescription","role","alt","width","height","min","max","step","for"};
        for(auto& a:node->attributes) {
            if(node->elementType=="icon"&&(a.name=="name"||a.name=="color"))continue;
            auto kind=UIElements::attribute(node->elementType,a.name);
            if(kind==UIElements::AttributeKind::Event) {
                if(a.name!="click"&&a.name!="input"&&a.name!="change"&&a.name!="submit")fail("evento ainda nao suportado: "+a.name);
                out+=indent+"dom_event("+id+", "+stringExpr(a.name)+", "+std::to_string(callback(a.value))+");\n";continue;
            }
            if(!attrs.count(a.name))fail("atributo ainda nao suportado: "+a.name);
            if(a.name=="class" && wind) {auto cls=textLiteral(a.value);css+=jls::universal::utilityCss(cls); }
            attr(a.name,expr(a.value));
        }
        if(node->value) {
            out+=indent+"dom_content("+id+", "+expr(node->value)+");\n";
            // Plain global references are live; local parameters are snapshots.
            if(node->children.empty() && !inside && reactive(node->value)) {int b=++bindingCount;bindings+="    case "+std::to_string(b)+": return "+expr(node->value)+";\n";out+=indent+"dom_bind("+id+", "+std::to_string(b)+");\n";}
        }
        for(auto* child:node->children)out+=uiNode(child,id,indent);
        (void)def;return out;
    }
    std::string declarations(ObjectNode* node) {
        // Deliberately limited CSS subset; values cannot inject selectors or URLs.
        static const std::map<std::string,std::string> names={{"background","background"},{"backgroundColor","background-color"},{"fundo","background"},{"color","color"},{"cor","color"},{"padding","padding"},{"margin","margin"},{"gap","gap"},{"width","width"},{"height","height"},{"maxWidth","max-width"},{"minHeight","min-height"},{"fontSize","font-size"},{"fontFamily","font-family"},{"fontWeight","font-weight"},{"borderRadius","border-radius"},{"border","border"},{"display","display"},{"flexDirection","flex-direction"},{"alignItems","align-items"},{"justifyContent","justify-content"},{"textAlign","text-align"},{"raio","border-radius"},{"tamanhoFonte","font-size"},{"fonte","font-family"},{"gridTemplateColumns","grid-template-columns"},{"gridTemplateRows","grid-template-rows"},{"flexWrap","flex-wrap"},{"flexGrow","flex-grow"},{"minWidth","min-width"},{"maxHeight","max-height"},{"overflow","overflow"},{"opacity","opacity"},{"position","position"},{"top","top"},{"left","left"},{"right","right"},{"bottom","bottom"},{"zIndex","z-index"},{"transition","transition"},{"transicao","transition"},{"boxShadow","box-shadow"},{"cursor","cursor"},{"lineHeight","line-height"},{"letterSpacing","letter-spacing"},{"outline","outline"},{"escala","scale"},{"scale","scale"}};
        std::string out;for(auto& p:node->propriedades) {
            if(!names.count(p.first))fail("estilo ainda nao suportado: "+p.first);
            std::string value;if(p.second->tipo==NodeType::STYLE_LENGTH){auto* length=static_cast<StyleLengthNode*>(p.second);if(length->quantidade->tipo!=NodeType::NUMBER)fail("dimensao dinamica");value=std::to_string(static_cast<NumberNode*>(length->quantidade)->valor)+length->unidade;}
            else if(p.second->tipo==NodeType::NUMBER)value=std::to_string(static_cast<NumberNode*>(p.second)->valor);
            else value=textLiteral(p.second);
            if(value.empty()||value.size()>300||value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789#.,% _-")!=std::string::npos)fail("valor CSS nao suportado");
            out+=names.at(p.first)+":"+value+";";
        }return out;
    }
    std::string styleRule(const std::string& selector, ObjectNode* node) {
        std::vector<std::pair<std::string, ASTNode*>> properties;
        std::string nested;
        for (auto& p : node->propriedades) {
            if (p.second->tipo != NodeType::OBJECT) { properties.push_back(p); continue; }
            auto pseudo = p.first;
            if (pseudo == "foco") pseudo = "focus";
            if (pseudo == "ativo") pseudo = "active";
            if (pseudo == "desabilitado") pseudo = "disabled";
            if (pseudo != "hover" && pseudo != "focus" && pseudo != "active" && pseudo != "disabled") fail("bloco de estilo nao suportado: " + pseudo);
            nested += styleRule(selector + ":" + pseudo, static_cast<ObjectNode*>(p.second));
        }
        ObjectNode plain(properties);
        return selector + "{" + declarations(&plain) + "}\n" + nested;
    }
    void sheet(StyleSheetNode* node) {
        for (auto& rule : node->rules) {
            auto name = rule.name;
            if (rule.kind == StyleSheetNode::SelectorKind::Element) name = UIElements::webTagName(name);
            if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") != std::string::npos) fail("seletor invalido: " + name);
            std::string selector = "#jls-root ";
            if (rule.kind == StyleSheetNode::SelectorKind::Class) selector += ".";
            if (rule.kind == StyleSheetNode::SelectorKind::Id) selector += "#";
            selector += name;
            if (!rule.pseudo.empty()) {
                if (rule.pseudo != "hover" && rule.pseudo != "focus" && rule.pseudo != "active" && rule.pseudo != "disabled") fail("pseudoestado invalido");
                selector += ":" + rule.pseudo;
            }
            css += styleRule(selector, rule.declarations);
        }
    }
    std::string stmt(ASTNode* n,const std::string& indent="    ") {
        if(n->tipo==NodeType::VARIABLE) {
            auto* v=static_cast<VariableNode*>(n);
            if(!inside && v->nome==app)return {};
            auto value=expr(v->valor);
            if(!inside)return indent+var(v->nome)+" = "+value+";\n";
            if(v->palavra!="va"&&v->palavra!="let")fail("declaracao local nao suportada: "+v->palavra);
            if(locals.count(v->nome)||globals.count(v->nome))fail("sombreamento local nao suportado: "+v->nome);
            auto t=temp();locals.emplace(v->nome,t);return indent+"int "+t+" = "+value+";\n";
        }
        if(n->tipo==NodeType::FUNCTION)return {};
        if(n->tipo==NodeType::BLOCK) {auto saved=locals;std::string out=indent+"{\n";for(auto* c:static_cast<BlockNode*>(n)->comandos)out+=stmt(c,indent+"    ");locals=std::move(saved);return out+indent+"}\n";}
        if(n->tipo==NodeType::IF) {auto* i=static_cast<IfNode*>(n);auto saved=locals;auto out=indent+"if (truth("+expr(i->condicao)+")) {\n"+stmt(i->verdadeiro,indent+"    ")+indent+"}\n";locals=saved;if(i->falso){out+=indent+"else {\n"+stmt(i->falso,indent+"    ")+indent+"}\n";locals=saved;}return out;}
        if(n->tipo==NodeType::WHILE) {
            auto* w=static_cast<WhileNode*>(n); if(!inside)fail("while no escopo global ainda nao suportado"); auto saved=locals;
            ++loopDepth; auto body=stmt(w->corpo,indent+"    "); --loopDepth; locals=std::move(saved);
            return indent+"while (truth("+expr(w->condicao)+")) {\n"+indent+"    tick();\n"+body+indent+"}\n";
        }
        if(n->tipo==NodeType::BREAK||n->tipo==NodeType::CONTINUE) {
            if(!loopDepth)fail("controle de laco fora de laco");
            return indent+(n->tipo==NodeType::BREAK?"break;\n":"continue;\n");
        }
        if(n->tipo==NodeType::RETURN&&inside)return indent+"return "+expr(static_cast<ReturnNode*>(n)->valor)+";\n";
        if(n->tipo==NodeType::METHOD_CALL) {
            auto* m=static_cast<MethodCallNode*>(n);auto& a=m->argumentos;auto name=m->metodo;
            if(!m->argumentosNomeados.empty())fail("argumentos nomeados nao suportados");
            if(appMethod(m->objeto)) {
                if((name=="ui"||name=="uiAppend")&&a.size()==1&&a[0]->tipo==NodeType::UI_ELEMENT) {
                    hasUI=true;std::string out=indent+"{\n";if(name=="ui")out+=indent+"    dom_clear();\n";
                    for(auto* child:static_cast<UIElementNode*>(a[0])->children) { out+=uiNode(child,"0",indent+"    "); }
                    return out+indent+"}\n";
                }
                if((name=="backend"||name=="motor")&&a.size()==1&&textLiteral(a[0])=="web")return {};
                if(name=="wind"&&a.size()==1&&a[0]->tipo==NodeType::BOOLEAN&&!inside)return {};
                if((name=="open"||name=="abrir")&&a.empty())return {};
                if((name=="title"||name=="titulo")&&a.size()==1)return indent+call("dom_title",a)+";\n";
                if(name=="style"&&a.size()==1&&!inside) {
                    if(a[0]->tipo==NodeType::STYLE_SHEET) { sheet(static_cast<StyleSheetNode*>(a[0])); return {}; }
                    if(a[0]->tipo==NodeType::OBJECT) { css+=styleRule("#jls-root",static_cast<ObjectNode*>(a[0])); return {}; }
                }
            }
            if(isModule(m->objeto,"style")&&!inside&&a.size()==2&&a[1]->tipo==NodeType::OBJECT&&(name=="class"||name=="id"||name=="type")) {
                auto selector=textLiteral(a[0]);if(selector.empty()||selector.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")!=std::string::npos)fail("seletor invalido");
                css+=(name=="class"?".":name=="id"?"#":"")+selector+"{"+declarations(static_cast<ObjectNode*>(a[1]))+"}\n";return {};
            }
        }
        return indent+expr(n)+";\n";
    }
public:
    explicit Generator(Program& p):program(p){}
    Output generate() {
        for(auto* n:program.nodes) {
            if(n->tipo==NodeType::FUNCTION) {
                auto* f=static_cast<FunctionNode*>(n);if(f->asynchronous||std::any_of(f->valoresPadrao.begin(),f->valoresPadrao.end(),[](auto* v){return v!=nullptr;}))fail("async e parametros padrao ainda nao suportados");
                if(!functions.emplace(f->nome,f).second||globals.count(f->nome)||program.modules.count(f->nome)||f->nome==app) { fail("nome duplicado: "+f->nome); }
                functionIds[f->nome]=static_cast<int>(functionIds.size()+1);
            } else if(n->tipo==NodeType::VARIABLE) {
                auto* v=static_cast<VariableNode*>(n);if(program.modules.count(v->nome)||functions.count(v->nome)||globals.count(v->nome)||v->nome==app)fail("nome duplicado: "+v->nome);
                if(v->valor&&v->valor->tipo==NodeType::METHOD_CALL) {auto* m=static_cast<MethodCallNode*>(v->valor);if(isModule(m->objeto,"ui")&&(m->metodo=="window"||m->metodo=="janela")&&m->argumentos.empty()&&m->argumentosNomeados.empty()){if(!app.empty())fail("apenas uma janela web");app=v->nome;continue;}}
                if(v->palavra!="va"&&v->palavra!="let"&&v->palavra!="ins"&&v->palavra!="const")fail("declaracao nao suportada: "+v->palavra);
                if(v->palavra=="ins"||v->palavra=="const")constants.insert(v->nome);
                globals.emplace(v->nome,"g"+std::to_string(globals.size()));
            }
        }
        for(auto* n:program.nodes) if(n->tipo==NodeType::METHOD_CALL) {
            auto* m=static_cast<MethodCallNode*>(n);
            if(appMethod(m->objeto)&&m->metodo=="wind"&&m->argumentos.size()==1&&m->argumentos[0]->tipo==NodeType::BOOLEAN) wind=static_cast<BooleanNode*>(m->argumentos[0])->valor;
        }
        std::string code=R"C(typedef int H;
extern H hs(const char*, int);
extern H hn(double);
extern H hb(int);
extern double num(H);
extern int truth(H);
extern H bin(int,H,H);
extern H ha(void), ho(void);
extern void hap(H,H), hset(H,H,H);
extern H hassign(H,H,H,int), hget(H,H), hstr(H), hint(H), hfloat(H), show(H);
extern H json_parse(H), json_string(H);
extern void dom_clear(void);
extern H dom_node(H,H);
extern void dom_attr(H,H,H), dom_content(H,H), dom_event(H,H,int), dom_bind(H,int);
extern H dom_set_attr(H,H,H), dom_text(H,H), dom_value(H), dom_set_value(H,H), dom_title(H);
extern H store(H,H), load(H), route(H,H), navigate(H), web_fetch(H,int,int), web_request(H,H,int,int), remove_store(H);
extern void keep(H), tick(void);
)C";
        for(auto& g:globals)code+="static H "+g.second+";\n";
        auto signature=[&](FunctionNode* f){std::string s="static H f"+std::to_string(functionIds.at(f->nome))+"(";for(size_t i=0;i<f->parametros.size();++i){if(i)s+=", ";s+="H p"+std::to_string(i);}return s+(f->parametros.empty()?"void)":")");};
        for(auto& f:functions)code+=signature(f.second)+";\n";
        inside=true;for(auto& item:functions){auto* f=item.second;locals.clear();for(size_t i=0;i<f->parametros.size();++i){if(!locals.emplace(f->parametros[i],"p"+std::to_string(i)).second||globals.count(f->parametros[i])||f->parametros[i]==app)fail("parametro em conflito");}code+=signature(f)+" {\n    tick();\n"+stmt(f->corpo)+"    return 0;\n}\n";}
        inside=false;locals.clear();code+="void jls_run(void) {\n";for(auto* n:program.nodes)code+=stmt(n);code+="}\n";
        code+="void jls_event(int id, H arg) {\n    switch(id) {\n";for(auto& f:functions){auto arity=f.second->parametros.size();if(arity<=1)code+="    case "+std::to_string(functionIds.at(f.first))+": f"+std::to_string(functionIds.at(f.first))+"("+(arity?"arg":"")+"); break;\n";}code+="    default: __builtin_trap();\n    }\n}\n";
        code+="H jls_binding(int id) {\n    switch(id) {\n"+bindings+"    default: return 0;\n    }\n}\nvoid jls_roots(void) {\n";for(auto& g:globals)code+="    keep("+g.second+");\n";code+="}\n";
        return {code,DistFormat::css("*{box-sizing:border-box;}body{margin:0;font-family:system-ui,sans-serif;}#jls-root{display:block;min-height:100vh;}[hidden]{display:none!important;}[data-jls-layout=row]{display:flex;flex-direction:row;gap:8px;}[data-jls-layout=column]{display:flex;flex-direction:column;gap:8px;}button{cursor:pointer;}"+css,true),hasUI};
    }
};
}
