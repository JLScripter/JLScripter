#include "network/http/server/uploaded_file.hpp"

#include "runtime/core/value.hpp"
#include "runtime/core/function_spec.hpp"
#include <filesystem>
#include <fstream>
#include <stdexcept>

UploadedFile::UploadedFile(std::string field, std::string filenameValue,
                           std::string contentTypeValue, std::string dataValue)
    : NativeObject("uploaded_file"), fieldName(std::move(field)),
      safeFilename(std::filesystem::u8path(filenameValue).filename().u8string()),
      mimeType(std::move(contentTypeValue)), bytes(std::move(dataValue))
{
    if (safeFilename.empty())
        safeFilename = "upload.bin";
}

bool UploadedFile::possuiPropriedade(const std::string &name) const
{
    return name == "name" || name == "nome" || name == "filename" ||
           name == "contentType" || name == "tipoConteudo" ||
           name == "size" || name == "tamanho";
}

Value UploadedFile::obterPropriedade(const std::string &name) const
{
    if (name == "name" || name == "nome" || name == "filename")
        return Value::fromString(safeFilename);
    if (name == "contentType" || name == "tipoConteudo")
        return Value::fromString(mimeType);
    if (name == "size" || name == "tamanho")
        return Value::fromNumber(static_cast<double>(bytes.size()));
    throw std::runtime_error("Propriedade invalida no arquivo recebido: " + name);
}

bool UploadedFile::possuiMetodo(const std::string &name) const
{
    return name == "save" || name == "salvar" || name == "read" || name == "ler" || name == "readBytes" || name == "lerBytes";
}

Value UploadedFile::executarMetodo(const std::string &name, const std::vector<Value> &arguments)
{
    if (name == "readBytes" || name == "lerBytes")
    {
        NativeValidation::count(arguments.size(), 0, 0, "upload.readBytes");
        return Value::fromBytes(std::vector<std::uint8_t>(bytes.begin(), bytes.end()));
    }
    if (name == "read" || name == "ler")
    {
        if (!arguments.empty())
            throw std::runtime_error("arquivo.ler() nao recebe argumentos.");
        return Value::fromString(bytes);
    }
    if (name == "save" || name == "salvar")
    {
        if (arguments.size() != 1 || arguments[0].tipo != ValueType::STRING)
            throw std::runtime_error("arquivo.salvar(caminho) espera um caminho de texto fornecido pela aplicacao.");
        const std::filesystem::path destination = std::filesystem::u8path(arguments[0].texto);
        if (destination.empty() || destination.filename().empty())
            throw std::runtime_error("Destino de upload invalido.");
        std::error_code error;
        if (destination.has_parent_path())
            std::filesystem::create_directories(destination.parent_path(), error);
        if (error)
            throw std::runtime_error("Nao foi possivel criar a pasta do upload: " + error.message());
        std::ofstream output(destination, std::ios::binary | std::ios::trunc);
        if (!output)
            throw std::runtime_error("Nao foi possivel salvar o upload em: " + destination.u8string());
        output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (!output)
            throw std::runtime_error("Falha ao gravar o upload em: " + destination.u8string());
        return Value::fromString(destination.u8string());
    }
    throw std::runtime_error("Metodo invalido no arquivo recebido: " + name);
}

std::string UploadedFile::representar() const
{
    return "[Upload " + safeFilename + ", " + std::to_string(bytes.size()) + " bytes]";
}
