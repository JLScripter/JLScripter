#include "platform/external_url.hpp"

#include <cstdint>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include "platform/external_process.hpp"
#endif

void ExternalUrl::open(const std::string &url)
{
    if ((url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) ||
        url.find_first_of("\r\n") != std::string::npos || url.find('\0') != std::string::npos)
        throw std::runtime_error("UrlOpenError: somente URLs HTTP/HTTPS sem caracteres de controle podem ser abertas.");
#ifdef _WIN32
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, url.data(),
                                         static_cast<int>(url.size()), nullptr, 0);
    if (size <= 0)
        throw std::runtime_error("UrlOpenError: URL nao contem UTF-8 valido.");
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, url.data(), static_cast<int>(url.size()), wide.data(), size);
    const auto result = ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    const auto status = reinterpret_cast<std::uintptr_t>(result);
    if (status <= 32)
        throw std::runtime_error("UrlOpenError: Windows nao conseguiu abrir a URL (codigo " + std::to_string(status) + "). Confira o aplicativo/navegador padrao.");
#else
#ifdef __APPLE__
    const auto executable = ExternalProcess::localizar({"open"});
#else
    const auto executable = ExternalProcess::localizar({"termux-open-url", "xdg-open"});
#endif
    if (executable.empty())
        throw std::runtime_error("UrlOpenError: aplicativo de abertura de URLs nao foi encontrado.");
    const auto result = ExternalProcess::executar(executable, {url}, 10000);
    if (!result.iniciado || result.timedOut || result.exitCode != 0)
        throw std::runtime_error("UrlOpenError: o sistema nao conseguiu abrir a URL no navegador padrao.");
#endif
}
