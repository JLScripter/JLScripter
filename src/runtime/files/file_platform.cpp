#include "runtime/files/file_service.hpp"
#include <algorithm>
#include <cstdio>
#include <array>
#include <cerrno>
#include <chrono>
#include <random>
#include <system_error>
#ifdef _WIN32
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#endif

namespace jls::files::platform
{
    [[noreturn]] void openFailure(const std::string& operation,const std::filesystem::path& path)
    {
        const int saved=errno;
#ifdef _WIN32
        const auto native=GetLastError();
        if(native==ERROR_SHARING_VIOLATION || native==ERROR_LOCK_VIOLATION)
            error("FileBusyError","Arquivo bloqueado por outro processo.",operation,path);
#endif
        fail(std::error_code(saved?saved:EIO,std::generic_category()),operation,path);
    }
    namespace
    {
        int createDescriptor(const std::filesystem::path &path)
        {
#ifdef _WIN32
            return _wopen(path.c_str(), _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
#else
            return ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
#endif
        }
        void closeDescriptor(int descriptor)
        {
#ifdef _WIN32
            _close(descriptor);
#else
            ::close(descriptor);
#endif
        }
#ifdef _WIN32
        std::int64_t epoch(FILETIME value)
        {
            ULARGE_INTEGER ticks{};
            ticks.LowPart = value.dwLowDateTime;
            ticks.HighPart = value.dwHighDateTime;
            return static_cast<std::int64_t>(ticks.QuadPart / 10000) - 11644473600000LL;
        }
        bool permitted(const std::filesystem::path &path, DWORD access)
        {
            // Probe access without writing or truncating. Sharing violations mean that
            // this process cannot currently access the file, even if its ACL allows it.
            HANDLE file = CreateFileW(path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                      nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
            if (file == INVALID_HANDLE_VALUE)
                return false;
            CloseHandle(file);
            return true;
        }
#endif
    }

    Metadata metadata(const std::filesystem::path &path)
    {
        Metadata result;
        result.path = path;
        std::error_code code;
        const auto status = std::filesystem::status(path, code);
        if (code == std::errc::no_such_file_or_directory || status.type() == std::filesystem::file_type::not_found)
            return result;
        if (code)
            fail(code, "info", path);
        result.exists = true;
        result.type = std::filesystem::is_regular_file(status) ? "file" : std::filesystem::is_directory(status) ? "directory"
                                                                                                                : "special";
        if (result.type == "file")
        {
            result.size = std::filesystem::file_size(path, code);
            if (code)
                fail(code, "info", path);
        }
#ifdef _WIN32
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data))
            fail(std::error_code(static_cast<int>(GetLastError()), std::system_category()), "info", path);
        result.hidden = (data.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0;
        result.modified = epoch(data.ftLastWriteTime);
        result.created = epoch(data.ftCreationTime);
        result.accessed = epoch(data.ftLastAccessTime);
        result.readable = permitted(path, GENERIC_READ);
        result.writable = permitted(path, GENERIC_WRITE);
        result.executable = permitted(path, FILE_EXECUTE);
#else
        struct stat data{};
        if (::stat(path.c_str(), &data) != 0)
            fail(std::error_code(errno, std::generic_category()), "info", path);
#if defined(__APPLE__)
        result.modified = static_cast<std::int64_t>(data.st_mtimespec.tv_sec) * 1000 + data.st_mtimespec.tv_nsec / 1000000;
        result.accessed = static_cast<std::int64_t>(data.st_atimespec.tv_sec) * 1000 + data.st_atimespec.tv_nsec / 1000000;
        result.created = static_cast<std::int64_t>(data.st_birthtimespec.tv_sec) * 1000 + data.st_birthtimespec.tv_nsec / 1000000;
#else
        result.modified = static_cast<std::int64_t>(data.st_mtim.tv_sec) * 1000 + data.st_mtim.tv_nsec / 1000000;
        result.accessed = static_cast<std::int64_t>(data.st_atim.tv_sec) * 1000 + data.st_atim.tv_nsec / 1000000;
        // POSIX ctime is a metadata-change timestamp, not birth/creation time.
#endif
        result.readable = ::access(path.c_str(), R_OK) == 0;
        result.writable = ::access(path.c_str(), W_OK) == 0;
        result.executable = ::access(path.c_str(), X_OK) == 0;
        const auto name = path.filename().u8string();
        result.hidden = !name.empty() && name.front() == '.';
#endif
        return result;
    }

    bool exclusiveCreate(const std::filesystem::path &path)
    {
        const int descriptor = createDescriptor(path);
        if (descriptor < 0)
        {
            if (errno == EEXIST)
                return false;
            fail(std::error_code(errno, std::generic_category()), "create", path);
        }
        closeDescriptor(descriptor);
        return true;
    }

    void atomicReplace(const std::filesystem::path &path, std::string_view contents)
    {
        std::filesystem::path temporary;
        int descriptor = -1;
        std::random_device entropy;
        for (int attempt = 0; attempt < 32; ++attempt)
        {
            temporary = path;
            temporary += std::filesystem::u8path(".jls-tmp-" + std::to_string(entropy()) + "-" + std::to_string(entropy()));
            descriptor = createDescriptor(temporary);
            if (descriptor >= 0)
                break;
            if (errno != EEXIST)
                fail(std::error_code(errno, std::generic_category()), "atomicWrite", path);
        }
        if (descriptor < 0)
            error("FileBusyError", "Nao foi possivel reservar um arquivo temporario.", "atomicWrite", path);
        try
        {
            std::size_t offset = 0;
            while (offset < contents.size())
            {
                const auto length = static_cast<unsigned int>(std::min<std::size_t>(65536, contents.size() - offset));
#ifdef _WIN32
                const int count = _write(descriptor, contents.data() + offset, length);
#else
                const auto count = ::write(descriptor, contents.data() + offset, length);
#endif
                if (count <= 0)
                    error("FileWriteError", "Falha ao gravar arquivo temporario.", "atomicWrite", path);
                offset += static_cast<std::size_t>(count);
            }
#ifdef _WIN32
            if (_commit(descriptor) != 0)
                error("FileWriteError", "Falha ao sincronizar arquivo temporario.", "atomicWrite", path);
#else
            struct stat original{};
            if (::stat(path.c_str(), &original) == 0 && ::fchmod(descriptor, original.st_mode & 0777) != 0)
                fail(std::error_code(errno, std::generic_category()), "atomicWrite", path);
            if (::fsync(descriptor) != 0)
                error("FileWriteError", "Falha ao sincronizar arquivo temporario.", "atomicWrite", path);
#endif
            closeDescriptor(descriptor);
            descriptor = -1;
#ifdef _WIN32
            // ReplaceFile preserves the existing file's ACL instead of giving an
            // important configuration file the temporary file's default permissions.
            const auto retryUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
            for (;;)
            {
                const bool exists = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
                const BOOL done = exists ? ReplaceFileW(path.c_str(), temporary.c_str(), nullptr, 0, nullptr, nullptr)
                                         : MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH);
                if (done)
                    break;
                const auto code = GetLastError();
                // A reader without delete sharing can briefly hold either name.
                // Retry only those errors, reusing the fully synchronized temp.
                if ((code != ERROR_SHARING_VIOLATION && code != ERROR_LOCK_VIOLATION) ||
                    std::chrono::steady_clock::now() >= retryUntil)
                    fail(std::error_code(static_cast<int>(code), std::system_category()), "atomicWrite", path);
                Sleep(25);
            }
#else
            if (::rename(temporary.c_str(), path.c_str()) != 0)
                fail(std::error_code(errno, std::generic_category()), "atomicWrite", path);
#endif
        }
        catch (...)
        {
            if (descriptor >= 0)
                closeDescriptor(descriptor);
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            throw;
        }
    }

    bool moveSameVolume(const std::filesystem::path &source, const std::filesystem::path &destination)
    {
#ifdef _WIN32
        if (MoveFileExW(source.c_str(), destination.c_str(), MOVEFILE_WRITE_THROUGH))
            return true;
        const auto code = GetLastError();
        if (code == ERROR_NOT_SAME_DEVICE)
            return false;
        fail(std::error_code(static_cast<int>(code), std::system_category()), "move", source);
#else
        // Hard-link creation is atomic and refuses to replace an existing target.
        std::error_code code;
        std::filesystem::create_hard_link(source, destination, code);
        if (code == std::errc::cross_device_link || code == std::errc::operation_not_supported)
            return false;
        if (code)
            fail(code, "move", source);
        if (!std::filesystem::remove(source, code))
        {
            std::error_code ignored;
            std::filesystem::remove(destination, ignored);
            fail(code ? code : std::make_error_code(std::errc::io_error), "move", source);
        }
        return true;
#endif
    }
}
