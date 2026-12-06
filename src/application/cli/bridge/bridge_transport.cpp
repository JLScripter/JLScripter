#include "application/cli/bridge/bridge_transport.hpp"
#include <algorithm>
#ifdef _WIN32
#include <windows.h>
#endif

namespace jls::bridge
{
#ifdef _WIN32
    namespace
    {
        class PipeTransport final : public BridgeTransport
        {
            HANDLE pipe;
            bool io(void *data, DWORD size, DWORD &count, bool sending)
            {
                OVERLAPPED operation{};
                operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
                if (!operation.hEvent)
                    return false;
                const bool started = (sending ? WriteFile(pipe, data, size, &count, &operation) : ReadFile(pipe, data, size, &count, &operation)) != 0;
                bool success = started;
                if (!started && GetLastError() == ERROR_IO_PENDING)
                {
                    if (WaitForSingleObject(operation.hEvent, 1000) == WAIT_OBJECT_0)
                        success = GetOverlappedResult(pipe, &operation, &count, FALSE) != 0;
                    else
                    {
                        CancelIoEx(pipe, &operation);
                        GetOverlappedResult(pipe, &operation, &count, TRUE);
                    }
                }
                CloseHandle(operation.hEvent);
                return success;
            }

        public:
            explicit PipeTransport(HANDLE handle) : pipe(handle) {}
            ~PipeTransport() override { close(); }
            bool read(std::string &bytes) override
            {
                DWORD available = 0;
                if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr))
                    return false;
                if (!available)
                {
                    bytes.clear();
                    return true;
                }
                char buffer[4096];
                DWORD count = 0;
                if (!io(buffer, std::min<DWORD>(available, sizeof(buffer)), count, false))
                    return false;
                bytes.assign(buffer, count);
                return true;
            }
            bool write(const std::string &bytes) override
            {
                if (bytes.size() > 65536)
                    return false;
                DWORD count = 0;
                return io(const_cast<char *>(bytes.data()), static_cast<DWORD>(bytes.size()), count, true) && count == bytes.size();
            }
            void close() override
            {
                if (pipe != INVALID_HANDLE_VALUE)
                {
                    CloseHandle(pipe);
                    pipe = INVALID_HANDLE_VALUE;
                }
            }
        };
    }
#endif
    std::unique_ptr<BridgeTransport> BridgeTransport::connectLocalPipe(const std::string &name, unsigned long serverPid)
    {
#ifdef _WIN32
        const std::string prefix = "\\\\.\\pipe\\jlshell-";
        if (!serverPid || name.rfind(prefix, 0) != 0 || name.size() > 160)
            return {};
        if (!std::all_of(name.begin() + static_cast<std::ptrdiff_t>(prefix.size()), name.end(), [](unsigned char c)
                         { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; }))
            return {};
        const std::wstring path(name.begin(), name.end());
        HANDLE pipe = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (pipe == INVALID_HANDLE_VALUE)
            return {};
        ULONG owner = 0;
        if (!GetNamedPipeServerProcessId(pipe, &owner) || owner != serverPid)
        {
            CloseHandle(pipe);
            return {};
        }
        return std::make_unique<PipeTransport>(pipe);
#else
        (void)name;
        (void)serverPid;
        return {};
#endif
    }
}
