#!/usr/bin/env python3
"""Integration test for the native scheduler, using a real configured C++ graph.
Run on Linux with g++, CMake, Ninja, Python. CMake/Ninja only bootstrap fixture.
"""
from pathlib import Path
import subprocess, tempfile, sys
ROOT=Path(__file__).resolve().parents[2]
def run(args,cwd,code=0):
    p=subprocess.run([str(x) for x in args],cwd=cwd,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    print(p.stdout,end='')
    assert p.returncode==code,(args,p.returncode,p.stdout)
    return p.stdout
with tempfile.TemporaryDirectory() as name:
    d=Path(name); (d/'src').mkdir(); runner=d/'native-runner'
    run(['g++','-std=c++17','-Wall','-Wextra','-pthread','-I',ROOT/'src',ROOT/'tests/native_build/runner.cpp',ROOT/'src/platform/external_process.cpp','-o',runner],d)
    (d/'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.16)
project(JlsTest LANGUAGES CXX)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated.hpp COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/src/template.hpp ${CMAKE_CURRENT_BINARY_DIR}/generated.hpp DEPENDS src/template.hpp VERBATIM)
add_custom_target(generate DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/generated.hpp)
add_executable(jls src/main.cpp src/other.cpp)
add_dependencies(jls generate)
target_include_directories(jls PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
''')
    (d/'src/main.cpp').write_text('#include "generated.hpp"\n#include <iostream>\nint other();int main(){std::cout<<"JLScript "<<other()<<"\\n";return other()!=VALUE;}\n')
    other=d/'src/other.cpp'; other.write_text('int other(){return 7;}\n'); header=d/'src/template.hpp';header.write_text('#define VALUE 7\n')
    run(['cmake','-S','.','-B','build','-G','Ninja'],d);run(['ninja','-C','build','jls'],d)
    run([sys.executable,ROOT/'tools/import_native_build.py','--reuse'],d)
    def build(*args,code=0):return run([runner,'build','--strict',*args],d,code)
    assert '0 executadas' in build();assert '0 executadas' in build()
    other.write_text(other.read_text()+'// edit\n');assert '2 executadas' in build();assert '0 executadas' in build()
    header.write_text(header.read_text()+'// gen edit\n');assert '3 executadas' in build();assert '0 executadas' in build()
    assert '0 pendentes' in build('--status')
    good=other.read_text();other.write_text(good+'broken syntax\n');build(code=1);run([d/'build/jls'],d)
    other.write_text(good);assert '2 executadas' in build();run([d/'build/jls'],d)
    new=d/'src/new.cpp';new.write_text('int new_file;\n');assert 'adicionados/removidos' in build(code=1);new.unlink()
    (d/'jls-native-actions.txt').write_text('test|.|./build/jls\nsite|.|mkdir -p site-out && echo site > site-out/index.html\ninstaller|.|mkdir -p installer-out && cp build/jls installer-out/jls\n')
    run([runner,'update','--site','--installer','--strict'],d);assert (d/'site-out/index.html').is_file() and (d/'installer-out/jls').is_file()
    (d/'jls-native-actions.txt').write_text('test|.|false\nsite|.|touch should-not-exist\n');run([runner,'update','--site','--strict'],d,1);assert not (d/'should-not-exist').exists()
    print('PASS: native graph, cache, dependencies, error handling, inventory, local release hooks.')
