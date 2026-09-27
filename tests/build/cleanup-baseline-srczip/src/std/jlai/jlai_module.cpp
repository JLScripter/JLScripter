#include "jlai_module.hpp"
#include <stdexcept>

namespace
{
    Value indisponivel(const std::string &recurso)
    {
        throw std::runtime_error("JLS_AI: '" + recurso + "' esta preparada no runtime, mas o provedor de IA ainda nao foi configurado.");
    }
    Module *grupo(const std::string &nome, const std::vector<std::string> &metodos)
    {
        auto *modulo = new Module(nome);
        for (const auto &metodo : metodos)
            modulo->definirNativo(metodo, [nome, metodo](const std::vector<Value> &) -> Value
                                  { return indisponivel(nome + "." + metodo); });
        return modulo;
    }
    void adicionar(Module *raiz, const std::string &pt, const std::string &en,
                   const std::vector<std::string> &ptMetodos, const std::vector<std::string> &enMetodos)
    {
        raiz->definir(pt, Value::fromModule(grupo("jlai." + pt, ptMetodos)));
        raiz->definir(en, Value::fromModule(grupo("jlai." + en, enMetodos)));
    }
}

Module *JlaiModule::criar()
{
    auto *raiz = new Module("jlai");
    adicionar(raiz, "conversa", "chat", {"perguntar", "responder", "historico", "limpar", "nova"}, {"ask", "reply", "history", "clear", "new"});
    adicionar(raiz, "codigo", "code", {"criar", "corrigir", "refatorar", "otimizar", "documentar", "testes", "explicar"}, {"create", "fix", "refactor", "optimize", "docs", "tests", "explain"});
    adicionar(raiz, "traducao", "translate", {"texto", "codigo", "arquivo", "documento", "imagem", "audio", "video", "site"}, {"text", "code", "file", "document", "image", "audio", "video", "website"});
    adicionar(raiz, "imagem", "image", {"gerar", "editar", "descrever", "ocr", "resumir"}, {"generate", "edit", "describe", "ocr", "summary"});
    adicionar(raiz, "audio", "audio", {"transcrever", "falar", "resumir", "gerar"}, {"transcribe", "speak", "summary", "generate"});
    adicionar(raiz, "video", "video", {"analisar", "resumir", "legenda", "descrever"}, {"analyze", "summary", "subtitle", "describe"});
    adicionar(raiz, "pesquisa", "search", {"web", "noticias", "referencias", "resumir"}, {"web", "news", "references", "summary"});
    adicionar(raiz, "documento", "document", {"ler", "resumir", "explicar", "analisar"}, {"read", "summary", "explain", "analyze"});
    adicionar(raiz, "projeto", "project", {"analisar", "corrigir", "documentar", "gerar", "otimizar"}, {"analyze", "fix", "docs", "generate", "optimize"});
    for (const auto &nome : {"resumir", "reescrever", "corrigir", "expandir", "encurtar", "comparar", "organizar", "planejar", "gerar"})
        raiz->definirNativo(nome, [nome](const std::vector<Value> &) -> Value
                            { return indisponivel(std::string("jlai.") + nome); });
    for (const auto &nome : {"summary", "rewrite", "correct", "expand", "shorten", "compare", "organize", "plan", "generate"})
        raiz->definirNativo(nome, [nome](const std::vector<Value> &) -> Value
                            { return indisponivel(std::string("jlai.") + nome); });
    return raiz;
}
