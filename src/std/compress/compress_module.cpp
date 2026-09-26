#include "compress_module.hpp"

#include "../common/module_utils.hpp"
#include "../../runtime/module.hpp"

#include <archive.h>
#include <archive_entry.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace fs = std::filesystem;

namespace
{
struct ArchiveReadDeleter { void operator()(archive *a) const { if (a) archive_read_free(a); } };
struct ArchiveWriteDeleter { void operator()(archive *a) const { if (a) archive_write_free(a); } };
using ArchiveRead = std::unique_ptr<archive, ArchiveReadDeleter>;
using ArchiveWrite = std::unique_ptr<archive, ArchiveWriteDeleter>;

void verificar(int codigo, archive *a, const std::string &operacao)
{
    if (codigo < ARCHIVE_OK)
        throw std::runtime_error("#compress." + operacao + " falhou: " +
                                 (archive_error_string(a) ? archive_error_string(a) : "erro desconhecido"));
}

void adicionarArquivo(archive *saida, const fs::path &arquivo, const fs::path &nome)
{
    std::ifstream entrada(arquivo, std::ios::binary);
    if (!entrada) throw std::runtime_error("Arquivo nao encontrado: " + arquivo.string() + " (#compress.criar)");
    archive_entry *item = archive_entry_new();
    archive_entry_set_pathname(item, nome.generic_string().c_str());
    archive_entry_set_filetype(item, AE_IFREG);
    archive_entry_set_perm(item, 0644);
    archive_entry_set_size(item, static_cast<la_int64_t>(fs::file_size(arquivo)));
    verificar(archive_write_header(saida, item), saida, "criar");
    std::array<char, 64 * 1024> buffer{};
    while (entrada)
    {
        entrada.read(buffer.data(), buffer.size());
        if (entrada.gcount() > 0 && archive_write_data(saida, buffer.data(), static_cast<std::size_t>(entrada.gcount())) < 0)
        {
            archive_entry_free(item);
            verificar(ARCHIVE_FATAL, saida, "criar");
        }
    }
    archive_entry_free(item);
}

bool caminhoSeguro(const fs::path &relativo)
{
    if (relativo.empty() || relativo.is_absolute() || relativo.has_root_name()) return false;
    for (const auto &parte : relativo)
        if (parte == "..") return false;
    return true;
}

ArchiveRead abrirLeitura(const std::string &caminho)
{
    ArchiveRead entrada(archive_read_new());
    archive_read_support_filter_all(entrada.get());
    archive_read_support_format_all(entrada.get());
    archive_read_support_format_raw(entrada.get());
    verificar(archive_read_open_filename(entrada.get(), caminho.c_str(), 64 * 1024), entrada.get(), "abrir");
    return entrada;
}
}

Module *CompressModule::criar()
{
    auto *compress = new Module("compress");
    compress->definirNativo("criar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 2, 2, "compress.criar");
        const fs::path origem(ModuleUtils::texto(a, 0, "compress.criar"));
        const std::string destino = ModuleUtils::texto(a, 1, "compress.criar");
        if (!fs::exists(origem)) throw std::runtime_error("Arquivo nao encontrado: " + origem.string() + " (#compress.criar)");
        ArchiveWrite saida(archive_write_new());
        verificar(archive_write_set_format_zip(saida.get()), saida.get(), "criar");
        verificar(archive_write_open_filename(saida.get(), destino.c_str()), saida.get(), "criar");
        if (fs::is_regular_file(origem)) adicionarArquivo(saida.get(), origem, origem.filename());
        else
            for (const auto &item : fs::recursive_directory_iterator(origem))
                if (item.is_regular_file()) adicionarArquivo(saida.get(), item.path(), fs::relative(item.path(), origem));
        verificar(archive_write_close(saida.get()), saida.get(), "criar");
        return Value::fromBoolean(true);
    });
    compress->definirNativo("listar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "compress.listar");
        auto entrada = abrirLeitura(ModuleUtils::texto(a, 0, "compress.listar"));
        auto *lista = new List();
        archive_entry *item = nullptr;
        while (archive_read_next_header(entrada.get(), &item) == ARCHIVE_OK)
        {
            lista->adicionar(Value::fromString(archive_entry_pathname(item)));
            archive_read_data_skip(entrada.get());
        }
        return Value::fromLista(lista);
    });
    compress->definirNativo("extrair", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 2, 2, "compress.extrair");
        auto entrada = abrirLeitura(ModuleUtils::texto(a, 0, "compress.extrair"));
        const fs::path destino = fs::absolute(ModuleUtils::texto(a, 1, "compress.extrair")).lexically_normal();
        fs::create_directories(destino);
        ArchiveWrite disco(archive_write_disk_new());
        archive_write_disk_set_options(disco.get(), ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_PERM);
        archive_entry *item = nullptr;
        while (archive_read_next_header(entrada.get(), &item) == ARCHIVE_OK)
        {
            const fs::path relativo(archive_entry_pathname(item));
            if (!caminhoSeguro(relativo)) throw std::runtime_error("#compress.extrair bloqueou caminho inseguro: " + relativo.string());
            const auto tipo = archive_entry_filetype(item);
            if ((tipo != AE_IFREG && tipo != AE_IFDIR) || archive_entry_symlink(item) || archive_entry_hardlink(item))
                throw std::runtime_error("#compress.extrair bloqueou link ou tipo de entrada inseguro: " + relativo.string());
            const fs::path final = (destino / relativo).lexically_normal();
            const std::string base = destino.generic_string() + "/";
            if (final.generic_string().rfind(base, 0) != 0)
                throw std::runtime_error("#compress.extrair bloqueou Zip Slip: " + relativo.string());
            archive_entry_set_pathname(item, final.string().c_str());
            verificar(archive_write_header(disco.get(), item), disco.get(), "extrair");
            const void *buffer; std::size_t tamanho; la_int64_t offset;
            int codigo;
            while ((codigo = archive_read_data_block(entrada.get(), &buffer, &tamanho, &offset)) == ARCHIVE_OK)
            {
                const la_ssize_t escritos = archive_write_data_block(disco.get(), buffer, tamanho, offset);
                if (escritos < ARCHIVE_OK)
                    verificar(ARCHIVE_FATAL, disco.get(), "extrair");
            }
            if (codigo != ARCHIVE_EOF) verificar(codigo, entrada.get(), "extrair");
            verificar(archive_write_finish_entry(disco.get()), disco.get(), "extrair");
        }
        return Value::fromBoolean(true);
    });
    compress->definirNativo("gzip", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 2, "compress.gzip");
        const fs::path origem(ModuleUtils::texto(a, 0, "compress.gzip"));
        const std::string destino = a.size() == 2 ? ModuleUtils::texto(a, 1, "compress.gzip") : origem.string() + ".gz";
        ArchiveWrite saida(archive_write_new());
        verificar(archive_write_add_filter_gzip(saida.get()), saida.get(), "gzip");
        verificar(archive_write_set_format_raw(saida.get()), saida.get(), "gzip");
        verificar(archive_write_open_filename(saida.get(), destino.c_str()), saida.get(), "gzip");
        adicionarArquivo(saida.get(), origem, origem.filename());
        verificar(archive_write_close(saida.get()), saida.get(), "gzip");
        return Value::fromString(destino);
    });
    compress->definirNativo("gunzip", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 2, "compress.gunzip");
        const fs::path origem(ModuleUtils::texto(a, 0, "compress.gunzip"));
        fs::path destinoPadrao = origem;
        destinoPadrao.replace_extension();
        std::string destino = a.size() == 2 ? ModuleUtils::texto(a, 1, "compress.gunzip") : destinoPadrao.string();
        auto entrada = abrirLeitura(origem.string());
        archive_entry *item = nullptr;
        if (archive_read_next_header(entrada.get(), &item) != ARCHIVE_OK) verificar(ARCHIVE_FATAL, entrada.get(), "gunzip");
        std::ofstream saida(destino, std::ios::binary | std::ios::trunc);
        if (!saida) throw std::runtime_error("#compress.gunzip não conseguiu abrir '" + destino + "'.");
        std::array<char, 64 * 1024> buffer{};
        la_ssize_t lidos;
        while ((lidos = archive_read_data(entrada.get(), buffer.data(), buffer.size())) > 0) saida.write(buffer.data(), lidos);
        if (lidos < 0) verificar(static_cast<int>(lidos), entrada.get(), "gunzip");
        return Value::fromString(destino);
    });
    return compress;
}
