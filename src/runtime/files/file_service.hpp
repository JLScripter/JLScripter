#pragma once

#include "runtime/security/permission_broker.hpp"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace jls::files
{
    struct Metadata
    {
        std::filesystem::path path;
        std::string type = "missing";
        std::uintmax_t size = 0;
        bool exists = false, readable = false, writable = false, executable = false, hidden = false;
        std::optional<std::int64_t> modified, created, accessed;
    };
    struct Occurrence
    {
        std::size_t line, column;
    };

    // One filesystem implementation, used by Core namespaces, #fs and legacy #file.
    // Callers must declare their origin. Integrations do not inherit local authority.
    class FileService
    {
        system::RequestContext context;

    public:
        static constexpr std::size_t defaultReadLimit = 8 * 1024 * 1024;
        static constexpr std::size_t listLimit = 65536;
        explicit FileService(system::RequestContext request);
        static FileService local();
        static std::size_t readLimit();
        std::filesystem::path path(const std::string &value, bool write = false) const;
        bool exists(const std::string &value) const;
        void regular(const std::filesystem::path &value, const std::string &operation) const;
        std::string readRaw(const std::string &value, std::size_t limit = defaultReadLimit,
                            const std::string &operation = "read") const;
        std::string readText(const std::string &value) const;
        void scanText(const std::string &value, const std::function<bool(char32_t)> &visitor) const;
        std::string encoding(const std::string &value) const;
        bool create(const std::string &value) const;
        bool write(const std::string &value, std::string_view contents, bool append = false) const;
        void atomicWrite(const std::string &value, std::string_view contents) const;
        bool remove(const std::string &value) const;
        bool copy(const std::string &source, const std::string &destination, bool missingIsFalse = false, bool overwrite = false) const;
        bool move(const std::string &source, const std::string &destination) const;
        bool rename(const std::string &source, const std::string &name) const;
        Metadata info(const std::string &value) const;
        int compare(const std::string &left, const std::string &right) const;
        std::vector<Occurrence> findText(const std::string &value, const std::string &needle, bool firstOnly = false) const;
        std::size_t replaceText(const std::string &value, const std::string &oldValue, const std::string &newValue) const;
    };

    [[noreturn]] void error(const std::string &category, const std::string &message,
                            const std::string &operation = "file", const std::filesystem::path &path = {});
    [[noreturn]] void fail(const std::error_code &code, const std::string &operation,
                           const std::filesystem::path &path);
    namespace platform
    {
        [[noreturn]] void openFailure(const std::string &operation, const std::filesystem::path &path);
        Metadata metadata(const std::filesystem::path &path);
        bool exclusiveCreate(const std::filesystem::path &path);
        void atomicReplace(const std::filesystem::path &path, std::string_view contents);
        bool moveSameVolume(const std::filesystem::path &source, const std::filesystem::path &destination);
    }
}
