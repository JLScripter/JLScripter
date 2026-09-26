#include "file_module.hpp"

#include "../common/module_utils.hpp"
#include "../../runtime/module.hpp"

#include <filesystem>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace
{
std::runtime_error falha(const std::string &funcao, const fs::path &caminho,
                         const std::error_code &erro)
{
    return std::runtime_error("#file." + funcao + " falhou em '" + caminho.string() +
                              "': " + erro.message());
}

void garantirPai(const fs::path &caminho, const std::string &funcao)
{
    const fs::path pai = caminho.parent_path();
    if (pai.empty()) return;
    std::error_code erro;
    fs::create_directories(pai, erro);
    if (erro) throw falha(funcao, pai, erro);
}

Value escreverArquivo(const std::vector<Value> &argumentos, bool adicionar)
{
    ModuleUtils::quantidade(argumentos, 2, 2, adicionar ? "file.adicionar" : "file.escrever");
    const fs::path caminho(ModuleUtils::texto(argumentos, 0, adicionar ? "file.adicionar" : "file.escrever"));
    garantirPai(caminho, adicionar ? "adicionar" : "escrever");
    std::ofstream saida(caminho, std::ios::binary | (adicionar ? std::ios::app : std::ios::trunc));
    if (!saida) throw std::runtime_error("#file." + std::string(adicionar ? "adicionar" : "escrever") +
                                         " não conseguiu abrir '" + caminho.string() + "'.");
    saida << ModuleUtils::serializar(argumentos[1]);
    if (!saida) throw std::runtime_error("#file falhou ao gravar '" + caminho.string() + "'.");
    return Value::fromBoolean(true);
}

Value copiar(const fs::path &origem, const fs::path &destino, bool pasta)
{
    std::error_code erro;
    if (!fs::exists(origem, erro))
        throw std::runtime_error("Arquivo nao encontrado: " + origem.string() + " (#file.copiar)");
    garantirPai(destino, "copiar");
    if (pasta)
        fs::copy(origem, destino, fs::copy_options::recursive | fs::copy_options::overwrite_existing, erro);
    else
        fs::copy_file(origem, destino, fs::copy_options::overwrite_existing, erro);
    if (erro) throw falha("copiar", origem, erro);
    return Value::fromBoolean(true);
}

Value mover(const fs::path &origem, const fs::path &destino)
{
    std::error_code erro;
    if (!fs::exists(origem, erro))
        throw std::runtime_error("Arquivo nao encontrado: " + origem.string() + " (#file.mover)");
    garantirPai(destino, "mover");
    fs::rename(origem, destino, erro);
    if (erro) throw falha("mover", origem, erro);
    return Value::fromBoolean(true);
}
}

Module *FileModule::criar()
{
    auto *arquivo = new Module("file");
    auto *pasta = new Module("file.folder");

    arquivo->definirNativo("ler", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "file.ler");
        const fs::path caminho(ModuleUtils::texto(a, 0, "file.ler"));
        std::ifstream entrada(caminho, std::ios::binary);
        if (!entrada) throw std::runtime_error("Arquivo nao encontrado: " + caminho.string() + " (#file.ler)");
        return Value::fromString(std::string(std::istreambuf_iterator<char>(entrada), {}));
    });
    arquivo->definirNativo("escrever", [](const std::vector<Value> &a) { return escreverArquivo(a, false); });
    arquivo->definirNativo("adicionar", [](const std::vector<Value> &a) { return escreverArquivo(a, true); });
    arquivo->definirNativo("existe", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "file.existe");
        std::error_code erro;
        return Value::fromBoolean(fs::is_regular_file(ModuleUtils::texto(a, 0, "file.existe"), erro));
    });
    arquivo->definirNativo("copiar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 2, 2, "file.copiar");
        return copiar(ModuleUtils::texto(a, 0, "file.copiar"), ModuleUtils::texto(a, 1, "file.copiar"), false);
    });
    arquivo->definirNativo("mover", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 2, 2, "file.mover");
        return mover(ModuleUtils::texto(a, 0, "file.mover"), ModuleUtils::texto(a, 1, "file.mover"));
    });
    arquivo->definirNativo("excluir", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "file.excluir");
        const fs::path caminho(ModuleUtils::texto(a, 0, "file.excluir"));
        std::error_code erro;
        const bool removido = fs::remove(caminho, erro);
        if (erro) throw falha("excluir", caminho, erro);
        return Value::fromBoolean(removido);
    });
    arquivo->definirNativo("tamanho", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "file.tamanho");
        const fs::path caminho(ModuleUtils::texto(a, 0, "file.tamanho"));
        std::error_code erro;
        const auto bytes = fs::file_size(caminho, erro);
        if (erro) throw falha("tamanho", caminho, erro);
        return Value::fromNumber(static_cast<double>(bytes));
    });
    arquivo->definirNativo("info", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "file.info");
        const fs::path caminho(ModuleUtils::texto(a, 0, "file.info"));
        std::error_code erro;
        const bool existe = fs::exists(caminho, erro);
        auto *info = new Object();
        info->definir("nome", Value::fromString(caminho.filename().string()));
        info->definir("tamanho", Value::fromNumber(existe && fs::is_regular_file(caminho, erro)
                                                       ? static_cast<double>(fs::file_size(caminho, erro)) : 0));
        info->definir("extensao", Value::fromString(caminho.extension().string()));
        info->definir("pasta", Value::fromString(caminho.parent_path().string()));
        info->definir("existe", Value::fromBoolean(existe));
        return Value::fromObject(info);
    });

    pasta->definirNativo("criar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "file.pasta.criar");
        std::error_code erro;
        const fs::path caminho(ModuleUtils::texto(a, 0, "file.pasta.criar"));
        const bool criada = fs::create_directories(caminho, erro);
        if (erro) throw falha("pasta.criar", caminho, erro);
        return Value::fromBoolean(criada || fs::is_directory(caminho));
    });
    pasta->definirNativo("listar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "file.pasta.listar");
        const fs::path caminho(ModuleUtils::texto(a, 0, "file.pasta.listar"));
        std::error_code erro;
        if (!fs::is_directory(caminho, erro))
            throw std::runtime_error("Diretório não encontrado: " + caminho.string() + " (#file.pasta.listar)");
        auto *itens = new List();
        for (fs::directory_iterator it(caminho, erro), fim; !erro && it != fim; it.increment(erro))
            itens->adicionar(Value::fromString(it->path().filename().string()));
        if (erro) throw falha("pasta.listar", caminho, erro);
        return Value::fromLista(itens);
    });
    pasta->definirNativo("excluir", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "file.pasta.excluir");
        const fs::path caminho(ModuleUtils::texto(a, 0, "file.pasta.excluir"));
        std::error_code erro;
        const auto total = fs::remove_all(caminho, erro);
        if (erro) throw falha("pasta.excluir", caminho, erro);
        return Value::fromNumber(static_cast<double>(total));
    });
    pasta->definirNativo("existe", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "file.pasta.existe");
        std::error_code erro;
        return Value::fromBoolean(fs::is_directory(ModuleUtils::texto(a, 0, "file.pasta.existe"), erro));
    });
    pasta->definirNativo("copiar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 2, 2, "file.pasta.copiar");
        return copiar(ModuleUtils::texto(a, 0, "file.pasta.copiar"), ModuleUtils::texto(a, 1, "file.pasta.copiar"), true);
    });
    pasta->definirNativo("mover", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 2, 2, "file.pasta.mover");
        return mover(ModuleUtils::texto(a, 0, "file.pasta.mover"), ModuleUtils::texto(a, 1, "file.pasta.mover"));
    });

    arquivo->definir("pasta", Value::fromModule(pasta));
    return arquivo;
}
