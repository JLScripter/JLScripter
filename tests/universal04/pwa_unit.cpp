#include "application/cli/web_pwa.hpp"
#include <cassert>
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    namespace fs = std::filesystem;
    auto root = fs::path(argv[1]);
    if (!fs::create_directory(root)) return 2;
    JlsWeb::writeFile(root / "index.html", "<html><head><meta content=\"default-src 'none'; style-src 'self' 'unsafe-inline'; img-src data:; form-action 'none'; base-uri 'none'\"></head></html>");
    JlsWeb::enablePwa(root, false);
    for (auto name : {"manifest.webmanifest", "pwa-icon.svg", "service-worker.js", "pwa-register.js"}) assert(fs::is_regular_file(root/name));
    std::ifstream in(root/"index.html");
    std::string html(std::istreambuf_iterator<char>(in), {});
    assert(html.find("worker-src 'self'") != std::string::npos);
    assert(html.find("manifest.webmanifest") != std::string::npos);
}
