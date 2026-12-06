#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p webassembly/bin
${CXX:-g++} -std=c++17 -O0 -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc webassembly/compile-ui.cpp src/frontend/lexer/*.cpp src/frontend/parser/*.cpp src/frontend/ast/*.cpp src/diagnostics/jerror.cpp src/std/style/style_schema.cpp src/std/style/style_metadata.cpp src/std/ui/ui_schema.cpp src/runtime/time/duration.cpp src/runtime/core/{value,color_value,object,list,module,native_object,byte_buffer,function,error_value,function_spec}.cpp -lcrypto -o webassembly/bin/jls-wasm-ui-compile
