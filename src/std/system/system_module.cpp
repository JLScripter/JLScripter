#include "std/system/system_module.hpp"

#include "runtime/core/list.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace
{
        std::string texto(const std::vector<Value> &argumentos, size_t indice, const std::string &nome)
        {
                if (argumentos.size() <= indice || argumentos[indice].tipo != ValueType::STRING)
                        throw std::runtime_error(nome + " espera texto no argumento " + std::to_string(indice + 1) + ".");
                return argumentos[indice].texto;
        }

        Value listaDiretorio(const fs::path &caminho)
        {
                auto *lista = new List();
                for (const auto &item : fs::directory_iterator(caminho))
                        lista->adicionar(Value::fromString(item.path().filename().string()));
                return Value::fromLista(lista);
        }
}

Module *SystemModule::criar()
{
        auto *sistema = new Module("system");
        auto *arquivo = new Module("system.file");
        auto *pasta = new Module("system.folder");

        sistema->definirNativo("os", [](const std::vector<Value> &)
                               {
#ifdef _WIN32
                                       return Value::fromString("windows");
#elif __APPLE__
                                       return Value::fromString("macos");
#elif __linux__
                                       return Value::fromString("linux");
#else
                                       return Value::fromString("desconhecido");
#endif
                               });
        sistema->definirNativo("so", [](const std::vector<Value> &)
                               {
#ifdef _WIN32
                                       return Value::fromString("windows");
#elif __APPLE__
                                       return Value::fromString("macos");
#elif __linux__
                                       return Value::fromString("linux");
#else
                                       return Value::fromString("desconhecido");
#endif
                               });
        sistema->definirNativo("architecture", [](const std::vector<Value> &)
                               { return Value::fromString(sizeof(void *) == 8 ? "x64" : "x86"); });
        sistema->definirNativo("arquitetura", [](const std::vector<Value> &)
                               { return Value::fromString(sizeof(void *) == 8 ? "x64" : "x86"); });
        sistema->definirNativo("username", [](const std::vector<Value> &)
                               { const char* v = std::getenv("USERNAME"); if (!v) v = std::getenv("USER"); return Value::fromString(v ? v : ""); });
        sistema->definirNativo("usuario", [](const std::vector<Value> &)
                               { const char* v = std::getenv("USERNAME"); if (!v) v = std::getenv("USER"); return Value::fromString(v ? v : ""); });

        arquivo->definirNativo("exists", [](const std::vector<Value> &a)
                               { return Value::fromBoolean(fs::exists(texto(a, 0, "system.file.exists"))); });
        arquivo->definirNativo("existe", [](const std::vector<Value> &a)
                               { return Value::fromBoolean(fs::exists(texto(a, 0, "sistema.arquivo.existe"))); });
        arquivo->definirNativo("read", [](const std::vector<Value> &a)
                               { std::ifstream e(texto(a, 0, "system.file.read"), std::ios::binary); if (!e) throw std::runtime_error("Nao foi possivel abrir o arquivo."); return Value::fromString(std::string((std::istreambuf_iterator<char>(e)), {})); });
        arquivo->definirNativo("ler", [](const std::vector<Value> &a)
                               { std::ifstream e(texto(a, 0, "sistema.arquivo.ler"), std::ios::binary); if (!e) throw std::runtime_error("Nao foi possivel abrir o arquivo."); return Value::fromString(std::string((std::istreambuf_iterator<char>(e)), {})); });
        auto escrever = [](const std::vector<Value> &a)
        { const auto caminho = texto(a, 0, "file.write"); std::ofstream s(caminho, std::ios::binary); if (!s) throw std::runtime_error("Nao foi possivel escrever o arquivo."); s << texto(a, 1, "file.write"); return Value::null(); };
        arquivo->definirNativo("write", escrever);
        arquivo->definirNativo("escrever", escrever);
        arquivo->definirNativo("create", escrever);
        arquivo->definirNativo("criar", escrever);
        auto apagar = [](const std::vector<Value> &a)
        { return Value::fromBoolean(fs::remove(texto(a, 0, "file.delete"))); };
        arquivo->definirNativo("delete", apagar);
        arquivo->definirNativo("apagar", apagar);
        auto tamanho = [](const std::vector<Value> &a)
        { return Value::fromNumber(static_cast<double>(fs::file_size(texto(a, 0, "file.size")))); };
        arquivo->definirNativo("size", tamanho);
        arquivo->definirNativo("tamanho", tamanho);
        auto extensao = [](const std::vector<Value> &a)
        { return Value::fromString(fs::path(texto(a, 0, "file.extension")).extension().string()); };
        arquivo->definirNativo("extension", extensao);
        arquivo->definirNativo("extensao", extensao);

        auto criarPasta = [](const std::vector<Value> &a)
        { return Value::fromBoolean(fs::create_directories(texto(a, 0, "folder.create"))); };
        pasta->definirNativo("create", criarPasta);
        pasta->definirNativo("criar", criarPasta);
        auto apagarPasta = [](const std::vector<Value> &a)
        { return Value::fromNumber(static_cast<double>(fs::remove_all(texto(a, 0, "folder.delete")))); };
        pasta->definirNativo("delete", apagarPasta);
        pasta->definirNativo("apagar", apagarPasta);
        auto listar = [](const std::vector<Value> &a)
        { return listaDiretorio(texto(a, 0, "folder.list")); };
        pasta->definirNativo("list", listar);
        pasta->definirNativo("listar", listar);
        pasta->definirNativo("current", [](const std::vector<Value> &)
                             { return Value::fromString(fs::current_path().string()); });
        pasta->definirNativo("atual", [](const std::vector<Value> &)
                             { return Value::fromString(fs::current_path().string()); });
        auto entrar = [](const std::vector<Value> &a)
        { fs::current_path(texto(a, 0, "folder.cd")); return Value::fromString(fs::current_path().string()); };
        pasta->definirNativo("cd", entrar);
        pasta->definirNativo("entrar", entrar);

        sistema->definir("file", Value::fromModule(arquivo));
        sistema->definir("arquivo", Value::fromModule(arquivo));
        sistema->definir("folder", Value::fromModule(pasta));
        sistema->definir("pasta", Value::fromModule(pasta));
        return sistema;
}
