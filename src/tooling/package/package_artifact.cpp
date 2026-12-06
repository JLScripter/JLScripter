#include "tooling/package/package_artifact.hpp"
#include "application/cli/user_paths.hpp"
#include "network/http/client/http_client.hpp"
#include "diagnostics/runtime_error.hpp"
#include <archive.h>
#include <archive_entry.h>
#include <openssl/evp.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <memory>
#include <regex>
#include <set>
#include <sstream>
#include <iomanip>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
namespace fs = std::filesystem;
namespace jls::packages
{
    namespace
    {
        constexpr std::uintmax_t maxArchive = 128ULL * 1024 * 1024, maxExpanded = 512ULL * 1024 * 1024;
        std::string lower(std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c)
                           { return static_cast<char>(std::tolower(c)); });
            return s;
        }
        [[noreturn]] void unsafe(const std::string &message) { throw JLRuntimeError(JLErrorCode::PACKAGE_EXTRACTION, message, "packages", {}, {}, {}, {}, "Use apenas arquivos relativos comuns, sem links ou travessia de diretorios."); }
        void checkNode(const fs::path &path)
        {
            std::error_code ec;
            const auto status = fs::symlink_status(path, ec);
            if (ec || status.type() == fs::file_type::not_found)
                return;
            if (fs::is_symlink(status) || (!fs::is_regular_file(status) && !fs::is_directory(status)))
                unsafe("Link/arquivo especial proibido: " + path.u8string());
#ifdef _WIN32
            const auto attr = GetFileAttributesW(path.c_str());
            if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT))
                unsafe("Reparse point proibido: " + path.u8string());
#endif
            if (fs::is_regular_file(status) && fs::hard_link_count(path, ec) > 1)
                unsafe("Hardlink proibido: " + path.u8string());
        }
        void writeBytes(const fs::path &path, const std::string &bytes)
        {
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            if (!out || !out.write(bytes.data(), static_cast<std::streamsize>(bytes.size())) || !out.flush())
                throw JLRuntimeError(JLErrorCode::PACKAGE_DOWNLOAD, "Falha gravando pacote temporario.", "packages");
        }
    }
    void requireSafeRelative(const std::string &text)
    {
        if (text.empty() || text.size() > 1024 || text.front() == '/' || text.front() == '\\' || text.find_first_of(":\\") != std::string::npos || text.find('\0') != std::string::npos)
            unsafe("Caminho de pacote invalido: " + text);
        std::istringstream in(text);
        std::string part;
        while (std::getline(in, part, '/'))
        {
            if (part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ' || part.find_first_of("<>\"|?*") != std::string::npos || std::any_of(part.begin(), part.end(), [](unsigned char c)
                                                                                                                                                                             { return c < 32; }))
                unsafe("Caminho de pacote inseguro: " + text);
            const auto stem = lower(part.substr(0, part.find('.')));
            if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul" || std::regex_match(stem, std::regex("^(com|lpt)[1-9]$")))
                unsafe("Nome reservado no arquivo de pacote: " + part);
        }
        if (text.back() == '/')
            unsafe("Arquivo deve ter nome relativo normalizado.");
    }
    void requireSafeTree(const fs::path &path)
    {
        const auto absolute = fs::absolute(path).lexically_normal();
        for (auto current = absolute; !current.empty(); current = current.parent_path())
        {
            checkNode(current);
            if (current == current.root_path())
                break;
        }
        if (fs::is_directory(absolute))
        {
            std::size_t count = 0;
            std::uintmax_t bytes = 0;
            for (const auto &entry : fs::recursive_directory_iterator(absolute))
            {
                checkNode(entry.path());
                if (++count > 10000)
                    unsafe("Diretorio de pacote excede limite de arquivos.");
                if (entry.is_regular_file())
                {
                    bytes += entry.file_size();
                    if (bytes > maxExpanded)
                        unsafe("Diretorio de pacote excede 512 MiB.");
                }
            }
        }
    }
    std::string sha256File(const fs::path &path)
    {
        checkNode(path);
        std::ifstream in(path, std::ios::binary);
        if (!in)
            throw JLRuntimeError(JLErrorCode::PACKAGE_HASH, "Nao foi possivel ler arquivo para SHA-256.", "packages");
        std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        if (!ctx || EVP_DigestInit_ex(ctx.get(), EVP_sha256(), nullptr) != 1)
            throw JLRuntimeError(JLErrorCode::PACKAGE_HASH, "SHA-256 indisponivel.", "packages");
        std::array<char, 65536> chunk;
        while (in)
        {
            in.read(chunk.data(), chunk.size());
            if (in.gcount() > 0 && EVP_DigestUpdate(ctx.get(), chunk.data(), static_cast<std::size_t>(in.gcount())) != 1)
                throw JLRuntimeError(JLErrorCode::PACKAGE_HASH, "Falha SHA-256.", "packages");
        }
        if (!in.eof())
            throw JLRuntimeError(JLErrorCode::PACKAGE_HASH, "Leitura incompleta.", "packages");
        unsigned char hash[EVP_MAX_MD_SIZE];
        unsigned size = 0;
        if (EVP_DigestFinal_ex(ctx.get(), hash, &size) != 1)
            throw JLRuntimeError(JLErrorCode::PACKAGE_HASH, "Falha SHA-256.", "packages");
        std::ostringstream out;
        out << std::hex << std::setfill('0');
        for (unsigned i = 0; i < size; ++i)
            out << std::setw(2) << static_cast<int>(hash[i]);
        return out.str();
    }
    fs::path PackageDownloader::fetch(const std::string &source, const std::string &hash, std::uintmax_t size, const fs::path &staging)
    {
        if (size == 0 || size > maxArchive || !std::regex_match(hash, std::regex("^[0-9a-f]{64}$")))
            throw JLRuntimeError(JLErrorCode::PACKAGE_MANIFEST, "Tamanho/hash invalido.", "packages");
        const auto cache = UserPaths::packageCache();
        requireSafeTree(cache);
        fs::create_directories(cache);
        const auto cached = cache / (hash + ".archive");
        if (fs::is_regular_file(cached) && fs::file_size(cached) == size && sha256File(cached) == hash)
            return cached;
        requireSafeTree(staging);
        const auto downloaded = staging / (hash + ".download");
        if (source.rfind("https://", 0) == 0)
        {
            std::string scheme, host, port, path;
            if (!HttpClient::separarUrl(source, scheme, host, port, path) || host.find('@') != std::string::npos || source.find_first_of("\r\n\t") != std::string::npos)
                throw JLRuntimeError(JLErrorCode::PACKAGE_DOWNLOAD, "URL de pacote invalida.", "packages");
            auto response = HttpClient::obter(source, static_cast<std::size_t>(size));
            if (!response.sucesso() || response.status != 200)
                throw JLRuntimeError(JLErrorCode::PACKAGE_DOWNLOAD, "Download HTTPS falhou: " + response.erro + " (HTTP " + std::to_string(response.status) + ")", "packages");
            writeBytes(downloaded, response.corpo);
        }
        else
        {
            const auto file = fs::u8path(source);
            if (!file.is_absolute() || source.find("://") != std::string::npos)
                throw JLRuntimeError(JLErrorCode::PACKAGE_DOWNLOAD, "Origem de pacote deve ser arquivo local ou HTTPS.", "packages");
            requireSafeTree(file);
            if (!fs::is_regular_file(file) || fs::file_size(file) != size)
                throw JLRuntimeError(JLErrorCode::PACKAGE_DOWNLOAD, "Arquivo de pacote ausente ou tamanho divergente.", "packages");
            fs::copy_file(file, downloaded, fs::copy_options::overwrite_existing);
        }
        if (fs::file_size(downloaded) != size || sha256File(downloaded) != hash)
            throw JLRuntimeError(JLErrorCode::PACKAGE_HASH, "SHA-256/tamanho diverge do registry; instalacao revertida.", "packages");
        const auto temporary = cache / (hash + "-" + staging.filename().u8string() + ".tmp");
        fs::copy_file(downloaded, temporary, fs::copy_options::overwrite_existing);
        if (fs::exists(cached))
            fs::remove(cached);
        fs::rename(temporary, cached);
        return cached;
    }
    void PackageInstaller::extract(const fs::path &file, const fs::path &destination)
    {
        requireSafeTree(destination);
        fs::create_directories(destination);
        std::unique_ptr<archive, decltype(&archive_read_free)> reader(archive_read_new(), archive_read_free);
        archive_read_support_filter_all(reader.get());
        archive_read_support_format_zip(reader.get());
        archive_read_support_format_tar(reader.get());
        if (archive_read_open_filename(reader.get(), file.u8string().c_str(), 65536) != ARCHIVE_OK)
            unsafe("Arquivo compactado invalido.");
        archive_entry *entry = nullptr;
        std::set<std::string> seen;
        std::uintmax_t total = 0;
        std::size_t count = 0;
        int status;
        while ((status = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK)
        {
            if (++count > 10000)
                unsafe("Pacote excede limite de arquivos.");
            const char *raw = archive_entry_pathname_utf8(entry);
            if (!raw)
                raw = archive_entry_pathname(entry);
            if (!raw)
                unsafe("Arquivo sem nome.");
            std::string relative(raw);
            const auto type = archive_entry_filetype(entry);
            if (type == AE_IFDIR && !relative.empty() && relative.back() == '/')
                relative.pop_back();
            requireSafeRelative(relative);
            if (!seen.insert(lower(relative)).second)
                unsafe("Arquivo duplicado no pacote: " + relative);
            if (archive_entry_symlink(entry) || archive_entry_hardlink(entry) || (type != AE_IFREG && type != AE_IFDIR))
                unsafe("Pacote contem link ou arquivo especial.");
            const auto path = destination / fs::u8path(relative);
            checkNode(path);
            if (type == AE_IFDIR)
            {
                fs::create_directories(path);
                continue;
            }
            const auto declared = archive_entry_size(entry);
            if (fs::exists(path))
                unsafe("Arquivo colide com entrada existente: " + relative);
            if (declared < 0 || static_cast<std::uintmax_t>(declared) > maxExpanded - total)
                unsafe("Pacote expandido excede 512 MiB.");
            fs::create_directories(path.parent_path());
            std::ofstream out(path, std::ios::binary);
            if (!out)
                unsafe("Falha criando arquivo extraido.");
            std::array<char, 65536> bytes;
            la_ssize_t n;
            std::uintmax_t actual = 0;
            while ((n = archive_read_data(reader.get(), bytes.data(), bytes.size())) > 0)
            {
                if (static_cast<std::uintmax_t>(n) > maxExpanded - total)
                    unsafe("Pacote expandido excessivo.");
                total += n;
                actual += n;
                if (!out.write(bytes.data(), n))
                    unsafe("Falha escrevendo arquivo extraido.");
            }
            if (n < 0 || actual != static_cast<std::uintmax_t>(declared) || !out.flush())
                unsafe("Arquivo extraido incompleto.");
        }
        if (status != ARCHIVE_EOF)
            unsafe("Arquivo compactado truncado ou invalido.");
        requireSafeTree(destination);
    }
}
