#include "application/cli/wasm_ui_generator.hpp"
#include "application/cli/wasm_ui_runtime.hpp"
#include <iostream>
int main(int argc,char** argv) {
    try {
        if(argc<3) throw std::runtime_error("usage: compiler source.jls output-dir [module ...]");
        JlsWasmUI::Program p; p.root=std::filesystem::canonical(argv[1]).parent_path();
        for(int i=3;i<argc;++i) p.module(argv[i],"");
        p.load(argv[1]);
        auto out=JlsWasmUI::Generator(p).generate();
        std::filesystem::path dest=argv[2];std::filesystem::create_directories(dest/"assets");
        std::ofstream(dest/"module.c")<<out.code;std::ofstream(dest/"assets/style.css")<<out.css;
        std::ofstream(dest/"index.html")<<JlsWasmUI::html;std::ofstream(dest/"loader.js")<<JlsWasmUI::loader;
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
