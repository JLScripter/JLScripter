#include "runtime/files/file_service.hpp"
#include "runtime/text/string_internal.hpp"
#include "runtime/text/utf8.hpp"
#include "diagnostics/runtime_error.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <system_error>

namespace fs = std::filesystem;
namespace jls::files
{
    [[noreturn]] void error(const std::string &category, const std::string &message, const std::string &operation, const fs::path &path)
    {
        const auto code = category == "FileNotFoundError" ? JLErrorCode::FILE_NOT_FOUND : category == "FilePathError" || category == "FileSizeError"   ? JLErrorCode::ARGUMENT
                                                                                      : category == "FileTypeError" || category == "FileEncodingError" ? JLErrorCode::TYPE
                                                                                                                                                       : JLErrorCode::FILE_OPERATION;
        JLRuntimeError failure(code, category + ": " + message + (path.empty() ? "" : "\nArquivo: " + path.u8string()),
                               operation, "path");
        failure.category = category;
        if (category == "FileNotFoundError")
            failure.hint = "ler/read nao cria arquivos. Confira o caminho informado.";
        throw failure;
    }
    [[noreturn]] void fail(const std::error_code &code, const std::string &operation, const fs::path &path)
    {
        if (code == std::errc::no_such_file_or_directory)
            error("FileNotFoundError", "Arquivo nao encontrado.", operation, path);
        if (code == std::errc::file_exists)
            error("FileExistsError", "O destino ja existe; ele nao foi sobrescrito.", operation, path);
        if (code == std::errc::permission_denied || code == std::errc::read_only_file_system || code == std::errc::operation_not_permitted)
            error("FilePermissionError", "O processo nao tem permissao para esta operacao.", operation, path);
        if (code == std::errc::device_or_resource_busy || code == std::errc::text_file_busy)
            error("FileBusyError", "O arquivo esta sendo usado por outro processo.", operation, path);
        if (code == std::errc::is_a_directory || code == std::errc::not_a_directory)
            error("FileTypeError", "O caminho nao possui o tipo esperado.", operation, path);
#ifdef _WIN32
        if (code.category() == std::system_category())
        {
            if (code.value() == 2 || code.value() == 3)
                error("FileNotFoundError", "Arquivo nao encontrado.", operation, path);
            if (code.value() == 5 || code.value() == 19)
                error("FilePermissionError", "Acesso ao arquivo negado.", operation, path);
            if (code.value() == 32 || code.value() == 33)
                error("FileBusyError", "Arquivo bloqueado por outro processo.", operation, path);
            if (code.value() == 80 || code.value() == 183)
                error("FileExistsError", "O destino ja existe.", operation, path);
        }
#endif
        error(operation == "read" ? "FileReadError" : operation == "write" || operation == "atomicWrite" ? "FileWriteError"
                                                                                                         : "FileOperationError",
              "Nao foi possivel concluir a operacao de arquivo.", operation, path);
    }
    namespace
    {
        void parent(const fs::path &path)
        {
            if (path.parent_path().empty())
                return;
            std::error_code code;
            fs::create_directories(path.parent_path(), code);
            if (code)
                fail(code, "write", path);
        }
        bool present(const fs::path &path)
        {
            std::error_code code;
            const auto status = fs::symlink_status(path, code);
            if (code == std::errc::no_such_file_or_directory || status.type() == fs::file_type::not_found)
                return false;
            if (code)
                fail(code, "info", path);
            return true;
        }
        void mutationTarget(const fs::path &path)
        {
            std::error_code code;
            const auto status = fs::symlink_status(path, code);
            if (code == std::errc::no_such_file_or_directory || status.type() == fs::file_type::not_found)
                return;
            if (code)
                fail(code, "write", path);
            if (!fs::is_regular_file(status))
                error("FileTypeError", "A operacao exige arquivo regular; diretorios e links nao serao alterados.", "write", path);
        }
        std::string prefixEncoding(std::ifstream &input)
        {
            unsigned char bytes[3]{};
            input.read(reinterpret_cast<char *>(bytes), 3);
            const auto count = input.gcount();
            input.clear();
            std::streamoff start = 0;
            std::string encoding = "utf-8";
            if (count >= 3 && bytes[0] == 0xef && bytes[1] == 0xbb && bytes[2] == 0xbf)
            {
                start = 3;
                encoding = "utf-8-bom";
            }
            else if (count >= 2 && bytes[0] == 0xff && bytes[1] == 0xfe)
            {
                start = 2;
                encoding = "utf-16-le";
            }
            else if (count >= 2 && bytes[0] == 0xfe && bytes[1] == 0xff)
            {
                start = 2;
                encoding = "utf-16-be";
            }
            input.seekg(start);
            return encoding;
        }
        class TextReader
        {
            std::ifstream input;
            fs::path path;
            std::size_t consumed = 0, limit;
            int byte()
            {
                const int value = input.get();
                if (value == std::char_traits<char>::eof())
                {
                    if (!input.eof())
                        error("FileReadError", "Falha durante leitura.", "read", path);
                    return -1;
                }
                if (++consumed > limit)
                    error("FileSizeError", "Leitura excede o limite configurado.", "read", path);
                return value;
            }
            int unit()
            {
                const int a = byte();
                if (a < 0)
                    return -1;
                const int b = byte();
                if (b < 0)
                    error("FileEncodingError", "UTF-16 incompleto. Use lerBytes/readBytes para dados binarios.", "read", path);
                return encoding == "utf-16-le" ? (a | (b << 8)) : ((a << 8) | b);
            }

        public:
            std::string encoding;
            TextReader(const fs::path &value, std::size_t maximum) : input(value, std::ios::binary), path(value), limit(maximum)
            {
                if (!input)
                    platform::openFailure("read", path);
                encoding = prefixEncoding(input);
            }
            bool next(char32_t &result)
            {
                if (encoding == "utf-16-le" || encoding == "utf-16-be")
                {
                    const int first = unit();
                    if (first < 0)
                        return false;
                    if (first >= 0xd800 && first <= 0xdbff)
                    {
                        const int second = unit();
                        if (second < 0xdc00 || second > 0xdfff)
                            error("FileEncodingError", "Par substituto UTF-16 invalido.", "read", path);
                        result = static_cast<char32_t>(0x10000 + ((first - 0xd800) << 10) + (second - 0xdc00));
                    }
                    else
                    {
                        if (first >= 0xdc00 && first <= 0xdfff)
                            error("FileEncodingError", "UTF-16 invalido.", "read", path);
                        result = static_cast<char32_t>(first);
                    }
                }
                else
                {
                    const int first = byte();
                    if (first < 0)
                        return false;
                    std::array<char, 4> bytes{};
                    bytes[0] = static_cast<char>(first);
                    const std::size_t count = first < 0x80 ? 1 : first >= 0xc2 && first <= 0xdf ? 2
                                                             : first >= 0xe0 && first <= 0xef   ? 3
                                                             : first >= 0xf0 && first <= 0xf4   ? 4
                                                                                                : 0;
                    if (!count)
                        error("FileEncodingError", "UTF-8 invalido; use lerBytes/readBytes para dados binarios.", "read", path);
                    for (std::size_t i = 1; i < count; ++i)
                    {
                        const int value = byte();
                        if (value < 0)
                            error("FileEncodingError", "UTF-8 incompleto.", "read", path);
                        bytes[i] = static_cast<char>(value);
                    }
                    std::size_t position = 0;
                    if (!utf8::next(std::string_view(bytes.data(), count), position, result))
                        error("FileEncodingError", "UTF-8 invalido; use lerBytes/readBytes para dados binarios.", "read", path);
                }
                if (result == 0 || (result < 32 && result != '\r' && result != '\n' && result != '\t' && result != '\f'))
                    error("FileEncodingError", "Conteudo binario/controlado; use lerBytes/readBytes.", "read", path);
                return true;
            }
        };
        std::string reencode(const std::string &text, const std::string &encoding)
        {
            if (encoding == "utf-8")
                return text;
            if (encoding == "utf-8-bom")
                return std::string("\xef\xbb\xbf") + text;
            std::string result = encoding == "utf-16-le" ? "\xff\xfe" : "\xfe\xff";
            const auto unit = [&](std::uint16_t value)
            {
                const char a = static_cast<char>(value & 255), b = static_cast<char>(value >> 8);
                result.push_back(encoding == "utf-16-le" ? a : b);
                result.push_back(encoding == "utf-16-le" ? b : a);
            };
            for (const auto cp : NativeText::decode(text))
            {
                if (cp <= 0xffff)
                    unit(static_cast<std::uint16_t>(cp));
                else
                {
                    const auto v = cp - 0x10000;
                    unit(static_cast<std::uint16_t>(0xd800 + (v >> 10)));
                    unit(static_cast<std::uint16_t>(0xdc00 + (v & 1023)));
                }
            }
            return result;
        }
    }

    FileService::FileService(system::RequestContext request) : context(std::move(request)) {}
    FileService FileService::local() { return FileService({system::Origin::UserTyped, true, true, false, {}}); }
    std::size_t FileService::readLimit()
    {
        const char *raw = std::getenv("JLS_FILE_MAX_READ_BYTES");
        if (!raw || !*raw)
            return defaultReadLimit;
        const std::string_view text(raw);
        std::size_t result = 0;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
        if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || !result || result > defaultReadLimit)
            error("FileSizeError", "JLS_FILE_MAX_READ_BYTES deve estar entre 1 e 8388608.");
        return result;
    }
    fs::path FileService::path(const std::string &value, bool write) const
    {
        if (value.empty() || value.find('\0') != std::string::npos || !utf8::valid(value))
            error("FilePathError", "Caminho deve ser texto UTF-8 nao vazio, sem byte nulo.");
        auto result = fs::u8path(value);
#ifdef _WIN32
        if (value.rfind("\\\\", 0) == 0 || value.rfind("//", 0) == 0)
            error("FilePathError", "Caminhos de rede e dispositivos nao sao aceitos pelo Core.");
        for (const auto &part : result.relative_path())
        {
            auto name = part.u8string();
            if(!name.empty() && name!="." && name!=".." && (name.back()==' ' || name.back()=='.'))
                error("FilePathError","Componentes com ponto/espaco final sao ambiguos no Windows.");
            if (name.find(':') != std::string::npos)
                error("FilePathError", "Fluxos alternativos/dispositivos nao sao caminhos de arquivo comuns.");
            name = name.substr(0, name.find('.'));
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c)
                           { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : static_cast<char>(c); });
            if (name == "CON" || name == "PRN" || name == "AUX" || name == "NUL" ||
                (name.size() == 4 && (name.rfind("COM", 0) == 0 || name.rfind("LPT", 0) == 0) && name[3] >= '1' && name[3] <= '9'))
                error("FilePathError", "Nome reservado de dispositivo Windows.");
        }
#endif
        auto request = context;
        if (request.origin != system::Origin::UserTyped)
        {
            std::error_code code;
            const auto absolute = fs::absolute(result, code);
            request.withinWorkspace = !code && system::PermissionBroker::within(absolute, request.workspace);
            if(!code)result=absolute.lexically_normal();
        }
        const auto capability = write ? system::Capability::WriteWorkspace : system::Capability::ReadWorkspace;
        if (system::PermissionBroker::authorize(request, capability) != system::Decision::Allow)
            error("FilePermissionError", "Este contexto nao tem autorizacao para acessar o filesystem.");
        return result;
    }
    void FileService::regular(const fs::path &value, const std::string &operation) const
    {
        std::error_code code;
        const auto status = fs::status(value, code);
        if (code == std::errc::no_such_file_or_directory || status.type() == fs::file_type::not_found)
            error("FileNotFoundError", "Arquivo nao encontrado.", operation, value);
        if (code)
            fail(code, operation, value);
        if (!fs::is_regular_file(status))
            error("FileTypeError", "O caminho nao e um arquivo regular.", operation, value);
    }
    bool FileService::exists(const std::string &value) const
    {
        const auto target = path(value);
        std::error_code code;
        const auto status = fs::status(target, code);
        if (code == std::errc::no_such_file_or_directory)
            return false;
        if (code)
            fail(code, "exists", target);
        return fs::is_regular_file(status);
    }
    std::string FileService::readRaw(const std::string &value, std::size_t limit,
                                     const std::string &operation) const
    {
        const auto target = path(value);
        regular(target, operation);
        std::error_code code;
        const auto size = fs::file_size(target, code);
        if (code)
            fail(code, operation, target);
        if (size > limit)
            error("FileSizeError", "Arquivo excede o limite de leitura.", operation, target);
        std::ifstream input(target, std::ios::binary);
        if (!input)
            platform::openFailure(operation, target);
        std::string result;
        std::array<char, 65536> chunk;
        while (input.read(chunk.data(), static_cast<std::streamsize>(chunk.size())) || input.gcount() > 0)
        {
            const auto count = static_cast<std::size_t>(input.gcount());
            if (count > limit - result.size())
                error("FileSizeError", "Arquivo cresceu alem do limite de leitura.", operation, target);
            result.append(chunk.data(), count);
        }
        if (!input.eof())
            error("FileReadError", "Falha durante leitura.", operation, target);
        return result;
    }
    void FileService::scanText(const std::string &value, const std::function<bool(char32_t)> &visitor) const
    {
        const auto target = path(value);
        regular(target, "read");
        TextReader reader(target, readLimit() * 32);
        char32_t cp;
        while (reader.next(cp))
            if (!visitor(cp))
                break;
    }
    std::string FileService::readText(const std::string &value) const
    {
        const auto target = path(value);
        regular(target, "read");
        const auto maximum = readLimit();
        TextReader reader(target, maximum);
        char32_t cp;
        std::string result;
        while (reader.next(cp))
        {
            std::string encoded;
            NativeText::append(encoded, cp);
            if (encoded.size() > maximum - result.size())
                error("FileSizeError", "Texto decodificado excede o limite.", "read", target);
            result += encoded;
        }
        return result;
    }
    std::string FileService::encoding(const std::string &value) const
    {
        const auto target = path(value);
        regular(target, "encoding");
        try
        {
            TextReader reader(target, readLimit() * 32);
            char32_t cp;
            while (reader.next(cp))
            {
            }
            return reader.encoding;
        }
        catch (const JLRuntimeError &failure)
        {
            if (failure.category == "FileEncodingError")
                return "unknown/binary";
            throw;
        }
    }
    bool FileService::create(const std::string &value) const
    {
        const auto target = path(value, true);
        mutationTarget(target);
        parent(target);
        return platform::exclusiveCreate(target);
    }
    bool FileService::write(const std::string &value, std::string_view contents, bool append) const
    {
        const auto target = path(value, true);
        mutationTarget(target);
        parent(target);
        std::ofstream output(target, std::ios::binary | (append ? std::ios::app : std::ios::trunc));
        if (!output)
            platform::openFailure("write", target);
        for (std::size_t at = 0; at < contents.size();)
        {
            const auto count = std::min<std::size_t>(65536, contents.size() - at);
            output.write(contents.data() + at, static_cast<std::streamsize>(count));
            at += count;
            if (!output)
                error("FileWriteError", "Falha ao gravar o arquivo.", "write", target);
        }
        output.flush();
        output.close();
        if (!output)
            error("FileWriteError", "Nao foi possivel concluir a gravacao.", "write", target);
        return true;
    }
    void FileService::atomicWrite(const std::string &value, std::string_view contents) const
    {
        const auto target = path(value, true);
        mutationTarget(target);
        parent(target);
        platform::atomicReplace(target, contents);
    }
    bool FileService::remove(const std::string &value) const
    {
        const auto target = path(value, true);
        if (!present(target))
            return false;
        mutationTarget(target);
        std::error_code code;
        const bool removed = fs::remove(target, code);
        if (code)
            fail(code, "remove", target);
        return removed;
    }
    bool FileService::copy(const std::string &source, const std::string &destination, bool missingIsFalse, bool overwrite) const
    {
        const auto from = path(source), to = path(destination, true);
        if (!present(from) && missingIsFalse)
            return false;
        regular(from, "copy");
        if (present(to))
        {
            if (!overwrite)
                error("FileExistsError", "O destino ja existe; nenhuma sobrescrita foi feita.", "copy", to);
            mutationTarget(to);
        }
        parent(to);
        std::error_code code;
        const bool copied = fs::copy_file(from, to,
                                          overwrite ? fs::copy_options::overwrite_existing : fs::copy_options::none, code);
        if (code)
            fail(code, "copy", from);
        return copied;
    }
    bool FileService::move(const std::string &source, const std::string &destination) const
    {
        const auto from = path(source, true), to = path(destination, true);
        regular(from, "move");
        mutationTarget(from);
        if (present(to))
            error("FileExistsError", "O destino ja existe; nenhuma sobrescrita foi feita.", "move", to);
        parent(to);
        if (platform::moveSameVolume(from, to))
            return true;
        copy(source, destination);
        if (compare(source, destination) != 0)
            error("FileOperationError", "A copia nao foi confirmada; a origem foi preservada.", "move", from);
        remove(source);
        return true;
    }
    bool FileService::rename(const std::string &source, const std::string &name) const
    {
        const auto from = path(source, true), newName = path(name, true);
        if (newName.has_parent_path() || newName.is_absolute() || name == "." || name == "..")
            error("FilePathError", "rename/renomear recebe apenas o novo nome; use move/mover para mudar de pasta.", "rename", newName);
        return move(source, (from.parent_path() / newName).u8string());
    }
    Metadata FileService::info(const std::string &value) const { return platform::metadata(path(value)); }
    int FileService::compare(const std::string &left, const std::string &right) const
    {
        const auto a = path(left), b = path(right);
        regular(a, "compare");
        regular(b, "compare");
        std::ifstream x(a, std::ios::binary);
        if (!x)
            platform::openFailure("read", a);
        std::ifstream y(b, std::ios::binary);
        if (!y)
            platform::openFailure("read", b);
        std::array<char, 65536> xb{}, yb{};
        for (;;)
        {
            x.read(xb.data(), static_cast<std::streamsize>(xb.size()));
            const auto nx = x.gcount();
            y.read(yb.data(), static_cast<std::streamsize>(yb.size()));
            const auto ny = y.gcount();
            if (x.bad() || y.bad())
                error("FileReadError", "Falha ao comparar arquivos.", "compare");
            for (std::streamsize i = 0; i < std::min(nx, ny); ++i)
            {
                const auto u = static_cast<unsigned char>(xb[static_cast<std::size_t>(i)]), v = static_cast<unsigned char>(yb[static_cast<std::size_t>(i)]);
                if (u != v)
                    return u < v ? -1 : 1;
            }
            if (nx != ny)
                return nx < ny ? -1 : 1;
            if (nx == 0)
                return 0;
        }
    }
    std::vector<Occurrence> FileService::findText(const std::string &value, const std::string &needle, bool firstOnly) const
    {
        const auto target = NativeText::decode(needle);
        if (target.empty() || target.size() > listLimit)
            error("FileSizeError", "Busca exige texto nao vazio com ate 65536 caracteres.", "findText");
        std::vector<std::size_t> prefix(target.size());
        for (std::size_t i = 1, j = 0; i < target.size(); ++i)
        {
            while (j && target[i] != target[j])
                j = prefix[j - 1];
            if (target[i] == target[j])
                ++j;
            prefix[i] = j;
        }
        std::vector<Occurrence> positions(target.size()), result;
        std::size_t matched = 0, index = 0, line = 1, column = 1;
        bool cr = false;
        scanText(value, [&](char32_t cp)
                 {
        positions[index%target.size()]={line,column};++index;
        while(matched&&target[matched]!=cp)matched=prefix[matched-1];
        if(target[matched]==cp)++matched;
        if(matched==target.size()) {
            if(result.size()==listLimit)error("FileSizeError","Busca excede 65536 ocorrencias.","findText");
            result.push_back(positions[(index-target.size())%target.size()]);
            if(firstOnly)return false;
            matched=prefix[matched-1];
        }
        if(cp=='\r'){++line;column=1;cr=true;}
        else if(cp=='\n'){if(!cr)++line;column=1;cr=false;}
        else {++column;cr=false;}
        return true; });
        return result;
    }
    std::size_t FileService::replaceText(const std::string &value, const std::string &oldValue, const std::string &newValue) const
    {
        path(value, true);
        if (oldValue.empty())
            error("FileEncodingError", "Texto a substituir nao pode ser vazio.", "replaceText");
        NativeText::validate(oldValue);
        NativeText::validate(newValue);
        const auto format = encoding(value);
        const auto text = readText(value);
        std::size_t count = 0, last = 0;
        std::string output;
        NativeText::matches(text, oldValue, false, [&](std::size_t at)
                            {
        NativeText::append(output,std::string_view(text).substr(last,at-last));NativeText::append(output,newValue);
        last=at+oldValue.size();++count;return true; });
        if (count)
        {
            NativeText::append(output, std::string_view(text).substr(last));
            atomicWrite(value, reencode(output, format));
        }
        return count;
    }
}
