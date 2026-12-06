#pragma once
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <cstdint>
#include <sstream>
#include <vector>
namespace JlsWeb {
namespace fs = std::filesystem;
inline void writeFile(const fs::path& p, const std::string& s) {
    std::ofstream out(p, std::ios::binary);
    out << s;
    out.close();
    if (!out) throw std::runtime_error("PWA: falha de escrita");
}
inline std::string fromHex(const std::string& text) {
    std::string out; out.reserve(text.size()/2);
    auto digit=[](char c){ return c<='9'?c-'0':c-'a'+10; };
    for(size_t i=0;i<text.size();i+=2) out.push_back(static_cast<char>((digit(text[i])<<4)|digit(text[i+1])));
    return out;
}
inline std::string icon192() { return fromHex(
    "89504e470d0a1a0a0000000d49484452000000c0000000c00802000000ddbefb50000001aa4944415478daedd8510d802014"
    "4051710478bf06b20b91e862206ad8c0a99be8f09c000aecee314d1131c15db3234040080801212010100242400808048480"
    "1010020201212004848040400808012120040402424008080181801010024240202004848010100808012120048480404008"
    "0801212010109de48faca3aeedb987976d797119e7df6e02e10a030121200484804040080801212010100242400808048480"
    "1010024240202004848010100808012120040402424008080181801010024240080804848010100202012120048480404008"
    "080121201010024240080801818010100242402020048480101008080121200404024240080801818010100242400808aecb"
    "3d5f56d7f6c3237e65d7655b4c205c610808048480101002020121a0f3bafd52131008c8f81110024240ee2f4c200464fc08"
    "0801c18f02727f090801193f02826379989d183c02d28d80a42320dd306040baf9a614114e019ff108080121201010024240"
    "0808048480101002020121200484804040080801212004040242400808018180101002424020200484801010080801212004"
    "84804040080801212010103dec54631a45aa551b9a0000000049454e44ae426082"
); }
inline std::string icon512() { return fromHex(
    "89504e470d0a1a0a0000000d49484452000002000000020008020000007b1a43ad000006084944415478daeddc4111c3300c"
    "00c1246300fa1a50b81852b818506894417f6d62699741351d9dab47f788d800a8e730020001004000001000000400000100"
    "4000001000000400000100400000100000040000010040000010000004000001004000001000000400000100400000100000"
    "0100400000100000040000010040000010000004000001004000001000000400000100400000100000040000010040000010"
    "0000040000010040000010000001004000001000000400000100400000100000040000010040000010000004000001004000"
    "0010000004000001004000001000000400000100400000100000040040000010000004000001004000001000000400000100"
    "4000001000000400000100400000100000040000010040000010000004000001004000001000000400400000100000040000"
    "0100400000100000040000010040000010000004000001004000001000000400000100400000100000040000010040000010"
    "000004000001001000006a6946f01fd77957fbc86376735e7d9ef80500800000200000080000020080000020000008000002"
    "0080000020000008000002008000002000000800000200800000200000080000020020000008000002008000002000000800"
    "0002008000002000000800000200800000200000080000020080000020000008000002008000002000000800000200200000"
    "0800000200800000200000080000020080000020000008000002008000002000000800000200800000200000080000020080"
    "0000200000080000020080000008000002008000002000000800000200800000200000080000020080000020000008000002"
    "0080000020000008000002008000002000000800000200800000080000020080000020000008000002008000002000000800"
    "0002008000002000000800000200800000200000080000020080000020000008000002008000002000000200800000200000"
    "0800000200800000200000080000020080000020000008000002008000002000000800000200800000200000080000020080"
    "0000200000020080000020000008000002008000002000000800000200800000200000080000020080000020000008000002"
    "0080000020000008000002008000002000000260040002008000002000000800000200800000200000080000020080000020"
    "0000080000020080000020000008000002008000002000000800000200800000200000020080000020000008000002008000"
    "0020000008000002008000002000000800000200800000f073cd08bebbcedb10f0555cd798dd10fc02004000001000000100"
    "40000010000004000001004000001000000400000100400000100000040000010040000010000004000001004000001000de"
    "62cc6e0820000008009eff8000002000000800eb73ff01010040000010007273ff0101004000f0fc070400000100400048c1"
    "fd0704000001004000c8cdfd0704000001c0f31f100000040000012005f71f100000040000012037f71f1000000400cf7f40"
    "0000100000048014dc7f4000001000000480dcdc7f40000010003cff01010040000010005270ff0101006079cd08f0f00701"
    "007b1f04007b1f1000ec7d4000b0f70101c0d20704007b1f1000ec7d4000b0f70101c0de0704007b1f1000ec7de0517b4498"
    "024041fe0d144000001000000400000100400000100000040000010040000010000004000001004000001000000400000100"
    "4000001000000400000100400000100000040040000010000004000001004000001000000400000100400000100000040000"
    "010040000010000004000001004000001000000400000100400000100000040040008c004000001000000400000100400000"
    "1000000400000100400000100000040000010040000010000004000001004000001000000400000100400000100000040040"
    "0000100000040000010040000010000004000001004000001000000400000100400000100000040000010040000010000004"
    "0000010040000010000004004000001000000400000100400000100000040000010040000010000004000001004000001000"
    "00040000010040000010000004000001004000001000000400000100a8eb03b72e309369f3018e0000000049454e44ae4260"
    "82"
); }
inline void enablePwa(const fs::path& root, bool wasm) {
    std::ifstream in(root / "index.html", std::ios::binary);
    if (!in) throw std::runtime_error("PWA: index.html ausente");
    std::string html(std::istreambuf_iterator<char>(in), {});
    in.close();
    if (!wasm) {
        const std::string policy = "default-src 'none'; style-src 'self' 'unsafe-inline'; img-src data:;";
        auto pos = html.find(policy);
        if (pos == std::string::npos) throw std::runtime_error("PWA: politica CSP desconhecida");
        html.replace(pos, policy.size(), "default-src 'none'; style-src 'self' 'unsafe-inline'; img-src data: 'self';" + std::string(" script-src 'self'; worker-src 'self'; manifest-src 'self';"));
    }
    auto head = html.find("</head>");
    if (head == std::string::npos) throw std::runtime_error("PWA: head ausente");
    html.insert(head, "    <link rel=\"manifest\" href=\"manifest.webmanifest\">\n    <meta name=\"theme-color\" content=\"#101010\">\n    <script src=\"pwa-register.js\" defer></script>\n");
    writeFile(root / "index.html", html);
    writeFile(root / "manifest.webmanifest", R"PWA({
    "name": "JLScript App",
    "short_name": "JLScript",
    "id": "./",
    "start_url": "./",
    "scope": "./",
    "display": "standalone",
    "background_color": "#101010",
    "theme_color": "#101010",
    "icons": [
        {"src":"pwa-icon-192.png","sizes":"192x192","type":"image/png","purpose":"any"},
        {"src":"pwa-icon-512.png","sizes":"512x512","type":"image/png","purpose":"any"},
        {"src":"pwa-icon.svg","sizes":"any","type":"image/svg+xml","purpose":"any"}
    ]
}
)PWA");
    writeFile(root / "pwa-icon.svg", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512"><rect width="512" height="512" rx="96" fill="#101010"/><path d="M120 120h80v220q0 52-52 52H96v-72h24zM240 120h72v200h104v72H240z" fill="#a855f7"/></svg>)SVG");
    writeFile(root / "pwa-register.js", "if ('serviceWorker' in navigator) {\n    navigator.serviceWorker.register('./service-worker.js').catch(console.error);\n}\n");
    writeFile(root / "pwa-icon-192.png", icon192());
    writeFile(root / "pwa-icon-512.png", icon512());
    std::vector<std::string> files={"index.html","manifest.webmanifest","pwa-icon.svg","pwa-icon-192.png","pwa-icon-512.png","pwa-register.js"};
    if(wasm) { files.push_back("loader.js"); files.push_back("example.wasm"); }
    if(fs::is_regular_file(root/"assets/style.css")) files.push_back("assets/style.css");
    if(fs::is_regular_file(root/"manifest.json")) files.push_back("manifest.json");
    std::uint64_t hash=14695981039346656037ULL;
    std::string assets="'./'";
    for(const auto& file:files) {
        assets+=", './"+file+"'";
        std::ifstream asset(root/file,std::ios::binary);
        if(!asset) throw std::runtime_error("PWA: asset ausente: "+file);
        for(unsigned char c:file) {hash^=c;hash*=1099511628211ULL;}
        for(char c;asset.get(c);) {hash^=static_cast<unsigned char>(c);hash*=1099511628211ULL;}
    }
    std::ostringstream version; version<<std::hex<<hash;
    writeFile(root / "service-worker.js", "const PREFIX = 'jls-shell-v2:' + self.registration.scope + ':';\nconst CACHE = PREFIX + '"+version.str()+"';\nconst ASSETS = ["+assets+R"JS(];
self.addEventListener('install', event => {
    event.waitUntil(caches.open(CACHE).then(cache => cache.addAll(ASSETS.map(path => new Request(path, {cache: 'reload'})))));
});
self.addEventListener('activate', event => {
    event.waitUntil(caches.keys().then(keys => Promise.all(keys.filter(key => key.startsWith(PREFIX) && key !== CACHE).map(key => caches.delete(key)))));
});
self.addEventListener('fetch', event => {
    if (event.request.method !== 'GET') return;
    const url = new URL(event.request.url);
    if (!ASSETS.some(asset => new URL(asset, self.registration.scope).href === url.href)) return;
    event.respondWith(caches.open(CACHE).then(async cache => (await cache.match(event.request)) || fetch(event.request)));
});
)JS");
}
}
