#pragma once
#include "application/cli/wasm_generator.hpp"
#include "application/cli/wasm_ui_generator.hpp"
#include "application/cli/wasm_ui_runtime.hpp"
#include "runtime/modules/library_manifest.hpp"
#include "platform/external_process.hpp"
#include <filesystem>
#include "application/cli/web_pwa.hpp"
namespace JlsWasm {
namespace fs = std::filesystem;
inline void write(const fs::path& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary);
    if (!(out << content)) throw std::runtime_error("WASM: falha de escrita");
}
inline int dist(const std::string& input, bool pwa = false) {
    auto entry = fs::canonical(fs::u8path(input));
    JlsWasmUI::Program program;
    program.root = entry.parent_path();
    if (entry.extension() == ".jlb") {
        for (const auto& binding : jls::libraries::explicitBindings(entry)) program.module(binding.module,binding.alias);
        entry = jls::libraries::entryFor(entry);
    } else if (entry.extension() == ".jls") {
        std::ifstream source(entry, std::ios::binary);
        if (!source || fs::file_size(entry)>1024*1024) throw std::runtime_error("WASM: fonte invalida");
        Lexer lexer(std::string(std::istreambuf_iterator<char>(source),{}));
        Parser parser(lexer.analisar());
        auto tree=parser.analisar();
        for (const auto& binding : jls::libraries::bindingsFor(entry,tree)) program.module(binding.module,binding.alias);
    }
    program.load(entry);
    const bool browser = !program.modules.empty() || program.done.size()>1 || !numericProgram(program.nodes);
    JlsWasmUI::Output web;
    std::string code;
    if (!browser) code=generateNodes(program.nodes);
    if(browser) { web=JlsWasmUI::Generator(program).generate();code=web.code; }
    auto clang = ExternalProcess::localizar({"clang.exe", "clang"});
    auto linker = ExternalProcess::localizar({"wasm-ld.exe", "wasm-ld"});
    if (clang.empty() || linker.empty()) throw std::runtime_error("WASM: instale LLVM Clang e wasm-ld no PATH");
    auto output = fs::current_path()/"dist";
    auto stage = fs::current_path()/".jls-wasm-stage";
    if (fs::exists(output) || fs::is_symlink(output))
        throw std::runtime_error("WASM: destino existente: " + output.u8string() + "; preserve antes de compilar");
    if (!fs::create_directory(stage))
        throw std::runtime_error("WASM: staging existente: " + stage.u8string() + "; verifique antes de remover");
    try {
        std::cout << "[1/3] Gerando codigo intermediario\n";
        write(stage/"module.c", code);
        std::cout << "[2/3] Compilando WebAssembly\n";
        std::vector<std::string> flags={"--target=wasm32", "-nostdlib", "-Wl,--no-entry", "-Wl,--export=jls_run", "-Wl,--allow-undefined", "-O2"};
        if(browser) flags.insert(flags.end(), {"-Wl,--export=jls_event", "-Wl,--export=jls_binding", "-Wl,--export=jls_roots", "-Wl,--export-memory"});
        flags.insert(flags.end(), {(stage/"module.c").u8string(), "-o", (stage/"example.wasm").u8string()});
        auto result = ExternalProcess::executar(clang, flags, 60000);
        if (!result.iniciado || result.exitCode != 0 || result.timedOut || result.cancelled || !fs::is_regular_file(stage/"example.wasm"))
            throw std::runtime_error("WASM: falha Clang/wasm-ld: " + result.erro + result.stderrText);
        fs::remove(stage/"module.c");
        if(browser) {
            fs::create_directory(stage/"assets");
            write(stage/"assets/style.css", web.css);
            write(stage/"index.html", JlsWasmUI::html);
            write(stage/"loader.js", JlsWasmUI::loader);
            write(stage/"manifest.json", R"JSON({
    "generator": "JLScript",
    "runtime": "wasm-ui-experimental",
    "entry": "index.html"
}
)JSON");
        } else {
        write(stage/"index.html", R"JLS(<!doctype html>
<html lang="pt-BR">
    <head>
        <meta charset="utf-8">
        <meta name="viewport" content="width=device-width, initial-scale=1">
        <link rel="icon" href="data:,">
        <title>JLScript WASM</title>
    </head>
    <body>
        <jls-app>
            <h1>JLScript WebAssembly</h1>
            <button id="run" disabled>Executar JLScript</button>
            <pre id="output" aria-live="polite"></pre>
        </jls-app>
        <script src="loader.js" defer></script>
    </body>
</html>
)JLS");
        write(stage/"loader.js", R"JLS("use strict";

customElements.define("jls-app", class extends HTMLElement {});

async function initialize() {
    const output = document.getElementById("output");
    const run = document.getElementById("run");

    try {
        const response = await fetch("example.wasm");
        if (!response.ok) {
            throw new Error(`HTTP ${response.status}`);
        }
        const { instance } = await WebAssembly.instantiate(
            await response.arrayBuffer(),
            { env: { emit(value) { output.textContent += `${value}\n`; } } }
        );
        run.onclick = () => {
            output.textContent = "";
            try {
                instance.exports.jls_run();
            } catch (error) {
                output.textContent += `WasmError: ${error.message}`;
            }
        };
        run.disabled = false;
        output.textContent = "Runtime pronto";
    } catch (error) {
        output.textContent = `WasmError: ${error.message}`;
    }
}

initialize();
)JLS");
        write(stage/"manifest.json", "{\n    \"generator\": \"JLScript\",\n    \"runtime\": \"wasm-aot-experimental\",\n    \"entry\": \"index.html\"\n}\n");
        }
        if (pwa) JlsWeb::enablePwa(stage, true);
        write(stage/"build-report.json", "{\n    \"wasmBytes\": "+std::to_string(fs::file_size(stage/"example.wasm"))+",\n    \"sourceFiles\": "+std::to_string(program.done.size())+"\n}\n");
        if (fs::exists(output) || fs::is_symlink(output)) throw std::runtime_error("WASM: destino ocupado");
        fs::rename(stage, output);
        std::cout << "[3/3] DIST WASM: " << output.u8string() << '\n';
        return 0;
    } catch (...) { std::error_code ec; fs::remove_all(stage, ec); throw; }
}
}
