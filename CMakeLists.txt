cmake_minimum_required(VERSION 3.20)

# Fonte unica de verdade da versao: installer/version.json.
# Qualquer alteracao nesse arquivo obriga o CMake a reconfigurar e
# regenerar generated/jls_version.hpp, reconstruindo o jls.exe.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/installer/version.json" JLS_VERSION_JSON)
string(JSON JLS_VERSION GET "${JLS_VERSION_JSON}" version)
string(JSON JLS_BUILD GET "${JLS_VERSION_JSON}" build)
string(JSON JLS_PUBLISHER GET "${JLS_VERSION_JSON}" publisher)
string(JSON JLS_REPOSITORY GET "${JLS_VERSION_JSON}" repository)
string(JSON JLS_WEBSITE GET "${JLS_VERSION_JSON}" website)
string(JSON JLS_UPDATE_MANIFEST_URL GET "${JLS_VERSION_JSON}" updateManifest)
project(JLScript VERSION ${JLS_VERSION})

option(JLS_BUILD_TESTS "Compila e registra os testes da JLScript" ON)
option(JLS_SHELL_ONLY "Compila apenas o JLShell independente" OFF)
option(JLS_ENABLE_HARDENING
	"Habilita protecoes compativeis do compilador e linker"
	ON
)
option(JLS_ENABLE_SANITIZERS
	"Habilita ASan/UBSan em builds de desenvolvimento"
	OFF
)
option(JLS_WARNINGS_AS_ERRORS
	"Trata warnings do codigo JLScript como erros"
	OFF
)
option(JLS_ENABLE_PHYSICAL_ADB_TESTS
	"Executa testes que dependem de um ADB/dispositivo real"
	OFF
)
option(JLS_ENABLE_POSTGRESQL_REAL_TESTS
	"Testa provider libpq com binarios oficiais locais preparados"
	OFF
)

if(JLS_BUILD_TESTS)

	add_executable(jls_repl_editor_unit
		tests/unit/repl_editor_test.cpp
		src/application/cli/repl/line_buffer.cpp
		src/application/cli/repl/bracket_matcher.cpp
		src/application/cli/repl/syntax_highlight.cpp
		src/frontend/lexer/keywords.cpp
		src/application/cli/terminal/vt_input.cpp
		src/application/cli/repl/line_renderer.cpp
		src/application/cli/repl/terminal_settings.cpp
		src/application/cli/terminal/terminal_output.cpp
		src/application/cli/theme/theme_manager.cpp
		src/application/cli/console_win32.cpp
		src/application/cli/terminal/terminal_backend.cpp
		src/application/cli/repl/line_editor.cpp
		src/application/cli/repl/completion_engine.cpp
		src/application/cli/repl/prompt_renderer.cpp
		src/application/cli/command_router.cpp
		src/application/cli/repl_history.cpp
		src/application/cli/user_paths.cpp
		src/runtime/security/permission_broker.cpp
	)
	target_include_directories(jls_repl_editor_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	set_target_properties(jls_repl_editor_unit
		PROPERTIES
			CXX_STANDARD 17
			CXX_STANDARD_REQUIRED ON
			CXX_EXTENSIONS OFF
	)
	if(WIN32)
		target_link_libraries(jls_repl_editor_unit PRIVATE shell32 advapi32)
	endif()
	add_test(NAME jlshell_editor_unit COMMAND jls_repl_editor_unit)
	set(BUILD_TESTING ON CACHE BOOL "CTest" FORCE)
else()
	set(BUILD_TESTING OFF CACHE BOOL "CTest" FORCE)
endif()

# Version consistency is tested against the same canonical metadata consumed
# by the runtime and packaging, not against a release literal in the test.

set_property(
	DIRECTORY
	APPEND
	PROPERTY
		CMAKE_CONFIGURE_DEPENDS
		"${CMAKE_CURRENT_SOURCE_DIR}/installer/version.json"
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Share actual per-file compiler options with editor tooling (Ninja/Makefiles).
# This is a default; callers can explicitly opt out for unsupported generators.
set(
	CMAKE_EXPORT_COMPILE_COMMANDS
	ON
	CACHE
		BOOL
		"Export compiler commands for editor tooling"
)

string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" JLS_PROCESSOR)
if(JLS_PROCESSOR MATCHES "^(aarch64|arm64)$")
	set(JLS_ARCH "arm64")
elseif(JLS_PROCESSOR MATCHES "^arm")
	set(JLS_ARCH "arm")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
	set(JLS_ARCH "x64")
else()
	set(JLS_ARCH "x86")
endif()
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()
set(JLS_BUILD_TYPE "${CMAKE_BUILD_TYPE}")

string(REPLACE "." ";" JLS_VERSION_PARTS "${JLS_VERSION}")
list(GET JLS_VERSION_PARTS 0 JLS_VERSION_MAJOR)
list(GET JLS_VERSION_PARTS 1 JLS_VERSION_MINOR)
list(GET JLS_VERSION_PARTS 2 JLS_VERSION_PATCH)

configure_file(
	"${CMAKE_CURRENT_SOURCE_DIR}/src/application/cli/jls_version.hpp.in"
	"${CMAKE_CURRENT_BINARY_DIR}/generated/jls_version.hpp"
	@ONLY
)

set(JLS_SHELL_ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/src/application/cli/terminal/standalone_main.cpp")
set(JLS_SHELL_SOURCES_FILE "${CMAKE_CURRENT_SOURCE_DIR}/src/tooling/build/jlshell-sources.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${JLS_SHELL_SOURCES_FILE}")
file(STRINGS "${JLS_SHELL_SOURCES_FILE}" JLS_SHELL_SOURCES)
add_executable(jlshell "${JLS_SHELL_ENTRY}" ${JLS_SHELL_SOURCES})
target_include_directories(jlshell PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_BINARY_DIR}/generated")
find_package(Threads REQUIRED)
target_link_libraries(jlshell PRIVATE Threads::Threads)
if(TARGET jls_repl_editor_unit)
	target_link_libraries(jls_repl_editor_unit PRIVATE Threads::Threads)
endif()
if(MSVC)
	target_compile_options(jlshell PRIVATE /W4 /permissive- /utf-8)
else()
	target_compile_options(jlshell PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(WIN32)
	target_link_libraries(jlshell PRIVATE shell32 advapi32)
	set(JLSHELL_WINDOWS_ICON "${CMAKE_CURRENT_SOURCE_DIR}/installer/icons/jlscript.ico")
	set(JLSHELL_WINDOWS_RESOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/jlshell-version.rc")
	configure_file(installer/windows/jlshell-version.rc.in "${JLSHELL_WINDOWS_RESOURCE}" @ONLY)
	set_source_files_properties("${JLSHELL_WINDOWS_RESOURCE}" PROPERTIES OBJECT_DEPENDS "${JLSHELL_WINDOWS_ICON}")
	target_sources(jlshell PRIVATE "${JLSHELL_WINDOWS_RESOURCE}")
	if(MINGW)
		# The portable shell must run without the compiler's MSYS2 DLLs.
		target_link_options(jlshell PRIVATE -static)
	endif()
endif()
include(CTest)
if(JLS_BUILD_TESTS)
	find_package(Python3 QUIET COMPONENTS Interpreter)
	if(Python3_Interpreter_FOUND)
		add_test(NAME jlshell_standalone
			COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_jlshell_standalone.py" "$<TARGET_FILE:jlshell>")
	endif()
endif()
install(TARGETS jlshell RUNTIME DESTINATION bin COMPONENT JLShell)
if(JLS_SHELL_ONLY)
	return()
endif()

# GLOB com CONFIGURE_DEPENDS: o CMake reconfigura automaticamente quando
# arquivos .cpp sao adicionados ou removidos de src/. Assim o jls.exe nunca
# carrega implementacao antiga nem ignora codigo novo.
file(GLOB_RECURSE SOURCES
	CONFIGURE_DEPENDS
	src/*.cpp
)
list(REMOVE_ITEM SOURCES "${JLS_SHELL_ENTRY}")

if(WIN32)
	set(JLS_WINDOWS_ICON
		"${CMAKE_CURRENT_SOURCE_DIR}/installer/icons/jlscript.ico"
	)

	set(JLS_WINDOWS_RESOURCE
		"${CMAKE_CURRENT_BINARY_DIR}/generated/jls-version.rc"
	)

	configure_file(
		"${CMAKE_CURRENT_SOURCE_DIR}/installer/windows/jls-version.rc.in"
		"${JLS_WINDOWS_RESOURCE}"
		@ONLY
	)

	set_source_files_properties("${JLS_WINDOWS_RESOURCE}"
		PROPERTIES OBJECT_DEPENDS "${JLS_WINDOWS_ICON}"
	)

	list(APPEND SOURCES "${JLS_WINDOWS_RESOURCE}")
endif()

add_executable(jls
	${SOURCES}
)

# One development catalog supplies VS Code and the native REPL. Node is a
# generator only, never embedded in jls.exe. Source releases include a snapshot
# for toolchains that do not install Node.
find_program(JLS_METADATA_NODE NAMES node node.exe)
set(JLS_NATIVE_METADATA
	"${CMAKE_CURRENT_BINARY_DIR}/generated/native_completion.hpp"
)
if(JLS_METADATA_NODE)
	file(GLOB_RECURSE JLS_METADATA_INPUTS
		CONFIGURE_DEPENDS
		"${CMAKE_CURRENT_SOURCE_DIR}/src/std/*.cpp"
		"${CMAKE_CURRENT_SOURCE_DIR}/src/std/*.hpp"
		"${CMAKE_CURRENT_SOURCE_DIR}/src/std/*.def"
		"${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/*.cpp"
		"${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/*.hpp"
		"${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/collections/*.def"
		"${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/text/*.def"
		"${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/http/*.def"
		"${CMAKE_CURRENT_SOURCE_DIR}/src/network/http/server/*.cpp"
		"${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/lexer/keywords.cpp"
		"${CMAKE_CURRENT_SOURCE_DIR}/src/application/cli/wasm_ui_generator.hpp"
		"${CMAKE_CURRENT_SOURCE_DIR}/src/application/cli/wasm_ui_runtime.hpp"
	)
	add_custom_command(
		OUTPUT "${JLS_NATIVE_METADATA}"
		COMMAND "${JLS_METADATA_NODE}"
			"${CMAKE_CURRENT_SOURCE_DIR}/vscode-extension/scripts/generate-library-metadata.js"
			--runtime-header "${JLS_NATIVE_METADATA}"
		DEPENDS
			${JLS_METADATA_INPUTS}
			"${CMAKE_CURRENT_SOURCE_DIR}/vscode-extension/scripts/generate-library-metadata.js"
			"${CMAKE_CURRENT_SOURCE_DIR}/vscode-extension/scripts/extract-official-contracts.js"
			"${CMAKE_CURRENT_SOURCE_DIR}/vscode-extension/scripts/extract-wasm-contracts.js"
			"${CMAKE_CURRENT_SOURCE_DIR}/vscode-extension/scripts/extract-ui-schema.js"
			"${CMAKE_CURRENT_SOURCE_DIR}/vscode-extension/scripts/calc-reference.js"
		VERBATIM
	)
	add_custom_target(jls_native_metadata DEPENDS "${JLS_NATIVE_METADATA}")
	add_dependencies(jls jls_native_metadata)
else()
	configure_file(
		"${CMAKE_CURRENT_SOURCE_DIR}/src/tooling/language/generated/native_completion.hpp"
		"${JLS_NATIVE_METADATA}"
		COPYONLY
	)
	message(STATUS
		"Node unavailable: using the checked-in native completion catalog snapshot"
	)
endif()

if(MSVC)
	target_compile_options(jls PRIVATE /W4 /permissive- /utf-8)
	if(JLS_WARNINGS_AS_ERRORS)
		target_compile_options(jls PRIVATE /WX)
	endif()
	if(JLS_ENABLE_HARDENING)
		target_compile_options(jls PRIVATE /GS /guard:cf)
		target_link_options(jls
			PRIVATE
				/DYNAMICBASE
				/NXCOMPAT
				/HIGHENTROPYVA
				/guard:cf
		)
	endif()
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
	target_compile_options(jls PRIVATE -Wall -Wextra -Wpedantic)
	if(JLS_WARNINGS_AS_ERRORS)
		target_compile_options(jls PRIVATE -Werror)
	endif()
	if(JLS_ENABLE_HARDENING)
		target_compile_options(jls PRIVATE -fstack-protector-strong)
		if(MINGW)
			target_link_options(jls
				PRIVATE
					-Wl,--dynamicbase
					-Wl,--nxcompat
					-Wl,--high-entropy-va
			)
		else()
			target_compile_options(jls PRIVATE -fPIE)
			target_link_options(jls PRIVATE -pie -Wl,-z,relro,-z,now)
		endif()
	endif()
	if(JLS_ENABLE_SANITIZERS)
		if(MINGW)
			message(FATAL_ERROR
				"JLS_ENABLE_SANITIZERS requer Clang/GCC com runtime ASan/UBSan disponivel; o pacote MinGW de release nao deve usar sanitizers."
			)
		endif()
		target_compile_options(jls
			PRIVATE
				-fsanitize=address,undefined
				-fno-omit-frame-pointer
		)
		target_link_options(jls PRIVATE -fsanitize=address,undefined)
	endif()
endif()

add_library(jls_sqlite STATIC
	third_party/sqlite/sqlite-amalgamation-3530400/sqlite3.c
)
target_include_directories(jls_sqlite
	PUBLIC third_party/sqlite/sqlite-amalgamation-3530400
)
target_compile_definitions(jls_sqlite
	PRIVATE
		SQLITE_THREADSAFE=1
		SQLITE_OMIT_LOAD_EXTENSION
)
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
	# Warning conhecido dentro do amalgamation upstream, nao no codigo JLScript.
	target_compile_options(jls_sqlite PRIVATE -Wno-stringop-overread)
endif()
target_link_libraries(jls PRIVATE jls_sqlite)
target_link_libraries(jls PRIVATE ${CMAKE_DL_LIBS})

find_package(OpenSSL 3.0 REQUIRED)
find_package(Threads REQUIRED)
target_link_libraries(jls PRIVATE Threads::Threads)
target_link_libraries(jls PRIVATE OpenSSL::Crypto)
find_package(LibArchive REQUIRED)
target_link_libraries(jls PRIVATE LibArchive::LibArchive)
find_package(ZLIB REQUIRED)
target_link_libraries(jls PRIVATE ZLIB::ZLIB)
find_package(CURL REQUIRED)
target_link_libraries(jls PRIVATE CURL::libcurl)
if(WIN32)
	# Os targets importados do MSYS2 apontam para bibliotecas de importacao
	# (*.dll.a), nao para as DLLs carregadas em tempo de execucao. Mantemos o
	# pacote Windows autocontido ao lado do jls.exe e falhamos na configuracao
	# se a toolchain nao possuir alguma dependencia obrigatoria.
	get_filename_component(JLS_TOOLCHAIN_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
	set(JLS_RUNTIME_DLL_LIST "${CMAKE_CURRENT_SOURCE_DIR}/installer/windows/runtime-dlls.txt")
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${JLS_RUNTIME_DLL_LIST}")
	file(STRINGS "${JLS_RUNTIME_DLL_LIST}" JLS_WINDOWS_RUNTIME_DLLS)
	foreach(JLS_RUNTIME_DLL_NAME IN LISTS JLS_WINDOWS_RUNTIME_DLLS)
		string(MAKE_C_IDENTIFIER "${JLS_RUNTIME_DLL_NAME}" JLS_RUNTIME_DLL_ID)
		find_file(JLS_RUNTIME_DLL_${JLS_RUNTIME_DLL_ID}
			NAMES
			"${JLS_RUNTIME_DLL_NAME}"
			PATHS
			"${JLS_TOOLCHAIN_BIN}"
			NO_DEFAULT_PATH
			REQUIRED
		)
		add_custom_command(
			TARGET jls
			POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different
				"${JLS_RUNTIME_DLL_${JLS_RUNTIME_DLL_ID}}" $<TARGET_FILE_DIR:jls>
			VERBATIM
		)
	endforeach()
endif()

target_include_directories(jls
	PRIVATE
		src
		"${CMAKE_CURRENT_BINARY_DIR}/generated"
)
target_include_directories(jls SYSTEM PRIVATE third_party/stb)

# Official COM SDK, pinned vendor files. No private source is sent or fetched.
option(JLS_ENABLE_WEBVIEW2 "Habilita renderer WebView2 no Windows" ON)
set(JLS_WEBVIEW2_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview2")
function(jls_enable_webview2 target)
	if(WIN32 AND JLS_ENABLE_WEBVIEW2)
		set(header "${JLS_WEBVIEW2_SDK_ROOT}/build/native/include/WebView2.h")
		set(loader
			"${JLS_WEBVIEW2_SDK_ROOT}/build/native/${JLS_ARCH}/WebView2Loader.dll"
		)
		if(NOT EXISTS "${header}" OR NOT EXISTS "${loader}")
			message(FATAL_ERROR
				"SDK WebView2 oficial ausente. Restaure third_party/webview2 ou configure -DJLS_ENABLE_WEBVIEW2=OFF para fallback Win32."
			)
		endif()
		file(SHA256 "${header}" header_hash)
		if(NOT
			header_hash
			STREQUAL
			"4e47763725f507235e8a12f35b9f41d7e348586153414c39fc1e9108875c181f"
		)
			message(FATAL_ERROR
				"WebView2 SDK header difere da versao oficial fixada 1.0.4314.35"
			)
		endif()
		file(READ "${JLS_WEBVIEW2_SDK_ROOT}/sdk-manifest.json" sdk_manifest)
		string(JSON
			expected_loader_hash GET
			"${sdk_manifest}"
			files
			"build/native/${JLS_ARCH}/WebView2Loader.dll"
		)
		file(SHA256 "${loader}" actual_loader_hash)
		if(NOT actual_loader_hash STREQUAL expected_loader_hash)
			message(FATAL_ERROR "WebView2Loader.dll difere do manifesto fixado")
		endif()
		target_include_directories(${target} SYSTEM
			PRIVATE "${JLS_WEBVIEW2_SDK_ROOT}/build/native/include"
		)
		target_compile_definitions(${target} PRIVATE JLS_HAVE_WEBVIEW2=1)
		target_link_libraries(${target} PRIVATE ole32 user32 gdi32 comctl32)
		add_custom_command(
			TARGET ${target}
			POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different "${loader}"
				"$<TARGET_FILE_DIR:${target}>/WebView2Loader.dll"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different
				"${JLS_WEBVIEW2_SDK_ROOT}/LICENSE.txt"
				"$<TARGET_FILE_DIR:${target}>/WebView2-LICENSE.txt"
			VERBATIM
		)
	endif()
endfunction()
jls_enable_webview2(jls)

if(WIN32)
	target_link_libraries(jls
		PRIVATE
			winhttp
			wininet
			bcrypt
			wintrust
			crypt32
			advapi32
			winmm
			ws2_32
			iphlpapi
			psapi
			shell32
			user32
			gdi32
			comctl32
	)
endif()

include(CTest)
if(BUILD_TESTING)
	find_package(Python3 QUIET COMPONENTS Interpreter)
	if(Python3_Interpreter_FOUND)
		add_test(
			NAME runtime_core_consistency
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" "JLS_NO_UPDATE_CHECK=1" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_core_consistency.py"
		)
		set_tests_properties(runtime_core_consistency PROPERTIES TIMEOUT 120)
		add_test(
			NAME runtime_strings_integration
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" "JLS_NO_UPDATE_CHECK=1" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_strings.py"
		)
		set_tests_properties(runtime_strings_integration PROPERTIES TIMEOUT 180)
		add_test(
			NAME runtime_files_integration
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" "JLS_NO_UPDATE_CHECK=1" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_files.py"
		)
		set_tests_properties(runtime_files_integration PROPERTIES TIMEOUT 180)
		add_test(
			NAME runtime_src_regressions
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" "JLS_NO_UPDATE_CHECK=1" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_src_regressions.py"
		)
		set_tests_properties(runtime_src_regressions PROPERTIES TIMEOUT 180)

		add_test(
			NAME runtime_collections_integration
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_collections.py"
		)
		set_tests_properties(runtime_collections_integration PROPERTIES TIMEOUT 180)
		if(CMAKE_EXPORT_COMPILE_COMMANDS
			AND
			CMAKE_GENERATOR
			MATCHES
			"Ninja|Makefiles"
			AND
			NOT
			MSVC
		)
			add_test(
				NAME cpp_editor_configuration
				COMMAND ${Python3_EXECUTABLE}
					"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/editor/audit_cpp_config.py"
					--build "${CMAKE_CURRENT_BINARY_DIR}"
			)
			set_tests_properties(cpp_editor_configuration PROPERTIES TIMEOUT 60)
		endif()
		add_test(
			NAME package_manager_real
			COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE}
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/packages/test_packages.py"
		)
		set_tests_properties(package_manager_real PROPERTIES TIMEOUT 120)
		add_test(
			NAME native_api_real
			COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_native_api.py"
		)
		set_tests_properties(native_api_real PROPERTIES TIMEOUT 180)
		add_test(
			NAME tester_readiness_real
			COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_tester_readiness.py"
		)
		set_tests_properties(tester_readiness_real PROPERTIES TIMEOUT 90)
		add_test(
			NAME ai_terminal_session_real
			COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" "JLS_NO_UPDATE_CHECK=1" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/ai/test_terminal_session.py"
		)
		set_tests_properties(ai_terminal_session_real
			PROPERTIES
				TIMEOUT 120
				RUN_SERIAL TRUE
		)
		add_test(
			NAME ui_stylesheet_runtime_real
			COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_ui_stylesheet.py"
		)
		set_tests_properties(ui_stylesheet_runtime_real
			PROPERTIES
				TIMEOUT 90
				RUN_SERIAL TRUE
		)
		add_test(
			NAME ui_document_runtime_real
			COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_ui_document.py"
		)
		set_tests_properties(ui_document_runtime_real
			PROPERTIES
				TIMEOUT 120
				RUN_SERIAL TRUE
		)
		add_test(
			NAME jlshell_commands_real
			COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_repl_commands.py"
		)
		set_tests_properties(jlshell_commands_real
			PROPERTIES
				TIMEOUT 90
				RUN_SERIAL TRUE
		)
		find_program(JLS_REGISTRY_TEST_NODE NAMES node node.exe)
		if(JLS_REGISTRY_TEST_NODE
			AND
			EXISTS
			"${CMAKE_CURRENT_SOURCE_DIR}/jls-registrer/cli/index.mjs"
		)
			add_test(
				NAME jlshell_registry_real
				COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
					"JLS_REGISTRY_NODE=${JLS_REGISTRY_TEST_NODE}" "PYTHONIOENCODING=utf-8"
					${Python3_EXECUTABLE} -B
					"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_registry_shell.py"
			)
			set_tests_properties(jlshell_registry_real
				PROPERTIES
					TIMEOUT 90
					RUN_SERIAL TRUE
			)
		endif()
		if(WIN32)
			add_test(
				NAME jlshell_editor_conpty_real
				COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
					"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
					"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_repl_editor_windows.py"
			)
			set_tests_properties(jlshell_editor_conpty_real
				PROPERTIES
					TIMEOUT 150
					RUN_SERIAL TRUE
			)
			add_test(
				NAME jlshell_completion_conpty_real
				COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
					"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
					"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_completion_windows.py"
			)
			set_tests_properties(jlshell_completion_conpty_real
				PROPERTIES
					TIMEOUT 60
					RUN_SERIAL TRUE
			)
			add_test(
				NAME jlshell_local_bridge_real
				COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
					"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
					"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_local_bridge_windows.py"
			)
			set_tests_properties(jlshell_local_bridge_real
				PROPERTIES
					TIMEOUT 90
					RUN_SERIAL TRUE
			)
		endif()
		add_test(
			NAME ai_settings_security
			COMMAND ${Python3_EXECUTABLE} -B -m unittest tests.ai.test_settings_security
		)
		set_tests_properties(ai_settings_security
			PROPERTIES
				WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
				TIMEOUT 60
		)
		add_test(
			NAME ai_providers_v2
			COMMAND ${CMAKE_COMMAND} -E env "PYTHONIOENCODING=utf-8"
				${Python3_EXECUTABLE} -B -m unittest tests.ai.test_providers_v2
		)
		set_tests_properties(ai_providers_v2
			PROPERTIES
				WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
				TIMEOUT 60
		)
		add_test(
			NAME ai_cloud_assistant
			COMMAND ${CMAKE_COMMAND} -E env "PYTHONIOENCODING=utf-8"
				${Python3_EXECUTABLE} -B -m unittest tests.ai.test_cloud_assistant
		)
		set_tests_properties(ai_cloud_assistant
			PROPERTIES
				WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
				TIMEOUT 60
		)
		add_test(
			NAME ai_provider_chain
			COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B -m unittest
				tests.ai.test_provider_chain tests.ai.test_native_copilot_worker
		)
		set_tests_properties(ai_provider_chain
			PROPERTIES
				WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
				TIMEOUT 60
		)
		add_test(
			NAME ai_terminal_agent
			COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B -m unittest
				tests.ai.test_terminal_agent
		)
		set_tests_properties(ai_terminal_agent
			PROPERTIES
				WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
				TIMEOUT 60
		)
		add_test(
			NAME ai_copilot_runtime
			COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
				"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B -m unittest
				tests.ai.test_copilot
		)
		set_tests_properties(ai_copilot_runtime
			PROPERTIES
				WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
				TIMEOUT 90
		)
		if(WIN32)
			add_test(
				NAME ai_copilot_conpty_real
				COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
					"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
					"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/ai/test_copilot_windows.py"
			)
			set_tests_properties(ai_copilot_conpty_real
				PROPERTIES
					TIMEOUT 90
					RUN_SERIAL TRUE
			)
			add_test(
				NAME ai_settings_conpty_real
				COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
					"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
					"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/ai/test_settings_windows.py"
			)
			set_tests_properties(ai_settings_conpty_real
				PROPERTIES
					TIMEOUT 120
					RUN_SERIAL TRUE
			)
			add_test(
				NAME ai_runtime_input_conpty_real
				COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
					"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
					"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/ai/test_runtime_input_windows.py"
			)
			set_tests_properties(ai_runtime_input_conpty_real
				PROPERTIES
					TIMEOUT 120
					RUN_SERIAL TRUE
			)
			add_test(
				NAME package_confirmation_conpty_real
				COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
					"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE}
					"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/packages/test_confirmation_windows.py"
			)
			set_tests_properties(package_confirmation_conpty_real PROPERTIES TIMEOUT 120)
		endif()
		if(JLS_ENABLE_POSTGRESQL_REAL_TESTS)
			add_test(
				NAME postgresql_provider_real
				COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
					"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE}
					"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/packages/test_postgresql_real.py"
			)
			set_tests_properties(postgresql_provider_real
				PROPERTIES
					TIMEOUT 180
					RUN_SERIAL TRUE
					SKIP_RETURN_CODE 77
			)
		endif()
	endif()
	add_test(
		NAME connector_tcp_loopback_real
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_tcp_integration.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/connector/internal_connector_tcp_loopback_test.jls"
			-Port 38471 -Expected
			"connected[\\s\\S]*tcp[\\s\\S]*127\\.0\\.0\\.1[\\s\\S]*38471[\\s\\S]*true[\\s\\S]*disconnected"
	)

	add_test(
		NAME mobile_rejects_generic_tcp
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_tcp_integration.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/connector/internal_mobile_tcp_incompatible_error.jls"
			-Port 38472 -Expected "TCP gen[\\s\\S]*identifica um celular"
	)

	add_test(
		NAME connector_tcp_refused
		COMMAND $<TARGET_FILE:jls> run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/connector/connector_tcp_refused_test.jls"
	)
	set_tests_properties(connector_tcp_refused
		PROPERTIES PASS_REGULAR_EXPRESSION "tcp"
	)

	if(JLS_ENABLE_PHYSICAL_ADB_TESTS)
		add_test(
			NAME connector_adb_devices_real
			COMMAND $<TARGET_FILE:jls> run
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/connector/connector_adb_devices_test.jls"
		)
		set_tests_properties(connector_adb_devices_real
			PROPERTIES
				PASS_REGULAR_EXPRESSION "\\["
				TIMEOUT 20
		)
	endif()

	add_test(
		NAME connector_adb_refused_real
		COMMAND $<TARGET_FILE:jls> run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/connector/connector_adb_refused_test.jls"
	)
	set_tests_properties(connector_adb_refused_real
		PROPERTIES PASS_REGULAR_EXPRESSION "timeout|error"
	)

	add_test(
		NAME connector_adb_missing
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/connector/connector_adb_missing_error.jls"
			-AdbPath
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/connector/adb-does-not-exist.exe"
			-Expected "ADB não encontrado"
	)

	add_test(
		NAME connector_adb_validation
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/connector/connector_adb_validation_error.jls"
			-Expected "IPv4 inválido"
	)

	add_test(
		NAME connector_adb_pair_validation
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/connector/connector_adb_pair_validation_error.jls"
			-Expected "6 dígitos"
	)

	add_test(
		NAME connector_bluetooth_discovery
		COMMAND $<TARGET_FILE:jls> run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/connector/connector_bluetooth_list_test.jls"
	)

	add_test(
		NAME named_arguments_runtime
		COMMAND $<TARGET_FILE:jls> run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e/runtime/functions/named_arguments_test.jls"
	)
	set_tests_properties(named_arguments_runtime
		PROPERTIES PASS_REGULAR_EXPRESSION "2000 ms"
	)

	add_test(
		NAME connector_named_timeout_real
		COMMAND $<TARGET_FILE:jls> run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/connector/connector_named_timeout_test.jls"
	)
	set_tests_properties(connector_named_timeout_real
		PROPERTIES PASS_REGULAR_EXPRESSION "adb"
	)

	add_test(
		NAME connector_all_named_real
		COMMAND $<TARGET_FILE:jls> run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/connector/connector_named_all_test.jls"
	)
	set_tests_properties(connector_all_named_real
		PROPERTIES PASS_REGULAR_EXPRESSION "127.0.0.1"
	)

	foreach(named_error_case IN ITEMS duplicate after_named unknown twice required)
		add_test(
			NAME named_argument_${named_error_case}
			COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
				$<TARGET_FILE:jls> -Fixture
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e/runtime/functions/named_argument_${named_error_case}_error.jls"
				-Expected "ArgumentError"
		)
	endforeach()

	add_test(
		NAME language_cleanup_runtime
		COMMAND $<TARGET_FILE:jls> run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e/core/syntax/language_cleanup_test.jls"
	)
	set_tests_properties(language_cleanup_runtime
		PROPERTIES PASS_REGULAR_EXPRESSION "https://example.com"
	)

	add_test(
		NAME import_alias_runtime
		COMMAND $<TARGET_FILE:jls> run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e/core/imports/import_alias_test.jls"
	)
	set_tests_properties(import_alias_runtime
		PROPERTIES PASS_REGULAR_EXPRESSION "9"
	)

	add_test(
		NAME package_external_manifest
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_package_manifest_test.ps1"
			-Jls $<TARGET_FILE:jls> -WorkDir "${CMAKE_CURRENT_BINARY_DIR}/package-test"
	)

	add_test(
		NAME http_server_lifecycle
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_http_lifetime_test.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/api/http_lifetime_shutdown_server.jls"
			-Port 39201
	)

	add_test(
		NAME http_api_express_real
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_http_api_express_test.ps1"
			-Jls $<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/api/http_api_express_server.jls"
			-Port 39202
	)
	add_test(
		NAME http_api_professional_real
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_http_api_professional_test.ps1"
			-Jls "$<TARGET_FILE:jls>" -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/api/http_api_professional_server.jls"
			-Port 39212
	)
	set_tests_properties(http_api_professional_real
		PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
	)

	add_test(
		NAME whatsapp_cloud_api_real
		COMMAND $<TARGET_FILE:jls> run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/whatsapp/whatsapp_cloud_api_real.jls"
	)
	set_tests_properties(whatsapp_cloud_api_real
		PROPERTIES PASS_REGULAR_EXPRESSION "200[\r\n]+true[\r\n]+.*Bearer token-de-teste.*messaging_product.*whatsapp.*phoneNumberId.*phone-123"
	)

	add_test(
		NAME phase1_official_modules
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_phase1_modules.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/common/phase1.test.jls"
			-ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)

	add_test(
		NAME file_missing_diagnostic
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/file/file_missing_error.jls"
			-Expected "JL005"
	)

	add_test(
		NAME database_sqlite_real
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_database_module.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/database/database.test.jls"
			-ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)

	add_test(
		NAME database_invalid_sql_diagnostic
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/database/database_invalid_sql_error.jls"
			-Expected "JL860"
	)

	add_test(
		NAME crypto_real
		COMMAND $<TARGET_FILE:jls> --no-color run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/crypto/crypto.test.jls"
	)
	set_tests_properties(crypto_real
		PROPERTIES PASS_REGULAR_EXPRESSION "abed27b9655ce8663ffd772a4aa6b7a3bf4bb66a81109253568caa2c190b1148"
	)

	add_test(
		NAME crypto_aes_authentication
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/crypto/crypto_auth_error.jls"
			-Expected "CryptoAuthenticationError"
	)

	add_test(
		NAME compress_real_and_zip_slip
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_compress_module.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/compress/compress.test.jls"
			-MaliciousFixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/compress/compress_zip_slip_error.jls"
			-ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)

	add_test(
		NAME xml_real_and_xxe_protection
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_xml_module.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/xml/xml.test.jls" -UnsafeFixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/xml/xml_xxe_error.jls"
			-ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)

	add_test(
		NAME process_real
		COMMAND $<TARGET_FILE:jls> --no-color run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/process/process.test.jls"
	)
	set_tests_properties(process_real
		PROPERTIES PASS_REGULAR_EXPRESSION "erro-processo"
	)

	add_test(
		NAME net_tcp_loopback_real
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_net_module.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/net/net_server.test.jls" -Port
			39451
	)

	add_test(
		NAME thread_isolated_parallel_real
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_thread_module.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/thread/thread.test.jls"
	)

	add_test(
		NAME test_module_and_cli_real
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_test_module_cli.ps1" -Jls
			$<TARGET_FILE:jls> -PassFixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/test/test_pass_fixture.jls"
			-FailFixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/test/test_fail_fixture.jls"
			-ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)
	set_tests_properties(test_module_and_cli_real
		PROPERTIES RESOURCE_LOCK jls_test_discovery
	)

	add_test(
		NAME cli_application_real
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_cli_module.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/cli/cli.test.jls"
	)

	add_test(
		NAME email_smtp_local_real
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_email_module.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/email/email.test.jls"
			-ServerScript
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/smtp_test_server.ps1" -ProjectRoot
			"${CMAKE_CURRENT_SOURCE_DIR}" -Port 39461
	)

	add_test(
		NAME official_all_libraries_smoke
		COMMAND $<TARGET_FILE:jls> --no-color test
	)
	set_tests_properties(official_all_libraries_smoke
		PROPERTIES
			WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
			PASS_REGULAR_EXPRESSION "[1-9][0-9]* testes passaram[\r\n]+0 falharam"
			RESOURCE_LOCK jls_test_discovery
	)

	add_test(
		NAME style_runtime
		COMMAND $<TARGET_FILE:jls> --no-color run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/style/style.test.jls"
	)
	set_tests_properties(style_runtime
		PROPERTIES PASS_REGULAR_EXPRESSION "STYLE_OK"
	)
	if(Python3_Interpreter_FOUND)
		add_test(
			NAME style_v3_runtime
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"JLS_NO_UPDATE_CHECK=1" "PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_style_v3.py"
		)
	endif()
	add_test(
		NAME official_library_aliases_en
		COMMAND $<TARGET_FILE:jls> --no-color run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/common/library_aliases_en.jls"
	)
	set_tests_properties(official_library_aliases_en
		PROPERTIES PASS_REGULAR_EXPRESSION "ALIASES_EN_OK"
	)
	add_test(
		NAME style_operator_disambiguation
		COMMAND $<TARGET_FILE:jls> --no-color run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/style/style_operator_disambiguation.jls"
	)
	set_tests_properties(style_operator_disambiguation
		PROPERTIES PASS_REGULAR_EXPRESSION "2[\r\n]+16"
	)

	if(WIN32)
		add_test(
			NAME ui_configuration
			COMMAND
				powershell.exe
				-NoProfile
				-ExecutionPolicy
				Bypass
				-File
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_ui_window.ps1"
				-Jls
				$<TARGET_FILE:jls>
				-Fixture
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_configuration.jls"
				# This fixture retains the default 8px white document margin;
				# the helper samples pixel (5,5), outside its styled body.
				-Expected
				"UI_CONFIG_OK"
				-ExpectedBackground
				16777215
		)
		set_tests_properties(ui_configuration PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)
	else()
		add_test(
			NAME ui_configuration
			COMMAND $<TARGET_FILE:jls> --no-color run
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_configuration.jls"
		)
		set_tests_properties(ui_configuration
			PROPERTIES PASS_REGULAR_EXPRESSION "UI_CONFIG_OK"
		)
	endif()
	add_test(
		NAME ui_invalid_element
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_invalid_element.jls"
			-Expected "JL901"
	)
	add_test(
		NAME ui_invalid_style
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_invalid_style.jls" -Expected
			"JL802"
	)
	if(WIN32)
		add_test(
			NAME ui_native_window
			COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_ui_window.ps1" -Jls
				$<TARGET_FILE:jls> -Fixture
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_window.jls"
		)
		add_test(
			NAME ui_v2_native_window
			COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_ui_v2_window.ps1" -Jls
				$<TARGET_FILE:jls> -Fixture
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_v2_window.jls"
		)
		add_test(
			NAME ui_device_preview_real
			COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_ui_preview.ps1" -Jls
				$<TARGET_FILE:jls> -Fixture
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_preview_window.jls"
		)
		add_test(
			NAME ui_v3_components_real
			COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_ui_v3_components.ps1" -Jls
				$<TARGET_FILE:jls> -Fixture
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_v3_components.jls"
		)
	endif()
	foreach(ui_v2_fixture
		IN
		ITEMS
		ui_v2_configuration
		ui_v2_pt_configuration
		ui_v2_table_configuration
		ui_v2_units
		ui_v2_elements
	)
		add_test(
			NAME ${ui_v2_fixture}
			COMMAND $<TARGET_FILE:jls> --no-color run
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/${ui_v2_fixture}.jls"
		)
		set_tests_properties(${ui_v2_fixture}
			PROPERTIES PASS_REGULAR_EXPRESSION "UI_V2_.*OK"
		)
	endforeach()
	foreach(ui_device_fixture IN ITEMS ui_device_metadata ui_device_metadata_en)
		add_test(
			NAME ${ui_device_fixture}
			COMMAND $<TARGET_FILE:jls> --no-color run
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/${ui_device_fixture}.jls"
		)
		set_tests_properties(${ui_device_fixture}
			PROPERTIES PASS_REGULAR_EXPRESSION "UI_DEVICE_.*_OK"
		)
	endforeach()
	add_test(NAME cli_targets_real COMMAND $<TARGET_FILE:jls> --no-color targets)
	set_tests_properties(cli_targets_real
		PROPERTIES PASS_REGULAR_EXPRESSION "Available JLScript targets"
	)
	add_test(
		NAME cli_doctor_android_real
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_doctor_target.ps1" -Jls
			$<TARGET_FILE:jls> -Target android
	)
	add_test(
		NAME windows_target_build_real
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_windows_target_build.ps1" -Jls
			$<TARGET_FILE:jls> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)
	add_test(
		NAME create_app_build_clean_real
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_create_app.ps1" -Jls
			$<TARGET_FILE:jls> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)
	add_test(
		NAME ui_v2_invalid_attribute
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_v2_invalid_attribute.jls"
			-Expected "JL905"
	)
	add_test(
		NAME ui_v2_invalid_unit
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_v2_invalid_unit.jls"
			-Expected "JL803"
	)

	add_test(
		NAME style_alias_runtime
		COMMAND $<TARGET_FILE:jls> --no-color run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/style/style_alias.jls"
	)
	set_tests_properties(style_alias_runtime
		PROPERTIES PASS_REGULAR_EXPRESSION "#ff0000[\r\n]+10[\r\n]+false"
	)

	add_test(
		NAME style_invalid_property
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/style/style_invalid_property.jls"
			-Expected "JL801"
	)

	add_test(
		NAME style_invalid_value
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/style/style_invalid_value.jls"
			-Expected "JL802"
	)

	foreach(style_error
		IN
		ITEMS
		style_invalid_hex
		style_invalid_transition
		style_invalid_dimension
	)
		add_test(
			NAME ${style_error}
			COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
				$<TARGET_FILE:jls> -Fixture
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/style/${style_error}.jls"
				-Expected "JL802"
		)
	endforeach()

	add_test(
		NAME compiler_and_bytecode_modes
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_build_modes.ps1" -Jls
			$<TARGET_FILE:jls> -SimpleFixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e/compiler/native_build_simple.jls"
			-ModuleFixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e/compiler/module_calls.jls"
			-StyleFixture "${CMAKE_CURRENT_SOURCE_DIR}/examples/ui/style_basico.jls"
			-UiFixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_v2_window.jls"
			-ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)

	add_test(
		NAME compiler_language_kit_e2e
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_language_kit.ps1" -Jls
			$<TARGET_FILE:jls> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)

	add_test(
		NAME selfhost_source_info_real
		COMMAND $<TARGET_FILE:jls> --no-color selfhost test
	)
	set_tests_properties(selfhost_source_info_real
		PROPERTIES
			WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
			PASS_REGULAR_EXPRESSION "SELFHOST_SOURCE_INFO"
	)

	foreach(legacy_case
		IN
		ITEMS
		importa
		importe
		usar
		apelido
		api_declaration
		lista_declaration
		info_dsl
		class_pack
		module_alias
	)
		add_test(
			NAME legacy_${legacy_case}_rejected
			COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_expected_failure.ps1" -Jls
				$<TARGET_FILE:jls> -Fixture
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e/core/syntax/legacy_${legacy_case}_error.jls"
				-Expected "JL003|JL002"
		)
	endforeach()

	add_test(
		NAME security_parser_limits
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/security/run_parser_limits.ps1" -Jls
			$<TARGET_FILE:jls>
	)
	add_test(
		NAME security_bytecode_validation
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/security/run_bytecode_validation.ps1" -Jls
			$<TARGET_FILE:jls>
	)
	add_test(
		NAME security_update_manifest
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/security/run_update_manifest_validation.ps1"
			-Jls $<TARGET_FILE:jls>
	)

	add_test(
		NAME professional_cli_and_repl
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_professional_cli.ps1" -Jls
			$<TARGET_FILE:jls> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}" -WorkDir
			"${CMAKE_CURRENT_BINARY_DIR}/professional-cli-test"
	)
	add_test(
		NAME cli_cmd_unicode_path
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_cmd_compat.ps1" -Batch
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_cmd_compat.cmd" -Jls
			$<TARGET_FILE:jls> -Fixture
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/fixtures/projeto com espaço ação/main.jls"
	)
	set_tests_properties(cli_cmd_unicode_path
		PROPERTIES PASS_REGULAR_EXPRESSION "unicode-cmd-ok"
	)

	add_executable(jls_module_registry_unit
		tests/unit/module_registry_test.cpp
		src/runtime/modules/module_registry.cpp
		src/runtime/modules/module_resolver.cpp
		src/runtime/core/function_spec.cpp
		src/runtime/core/module.cpp
		src/runtime/core/value.cpp
		src/runtime/core/color_value.cpp
		src/runtime/core/object.cpp
		src/runtime/core/list.cpp
		src/runtime/core/native_object.cpp
		src/runtime/core/function.cpp
		src/runtime/core/scope.cpp
		src/runtime/core/byte_buffer.cpp
	)
	target_include_directories(jls_module_registry_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_module_registry_unit PRIVATE OpenSSL::Crypto)
	add_test(NAME runtime_module_registry_unit COMMAND jls_module_registry_unit)
	add_test(
		NAME runtime_module_registry_real
		COMMAND jls
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e/runtime/module_registry.jls"
	)
	set_tests_properties(runtime_module_registry_real
		PROPERTIES
			WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
			PASS_REGULAR_EXPRESSION "MODULE_REGISTRY_REAL_OK"
			TIMEOUT 30
	)

	add_executable(jls_function_spec_unit
		tests/unit/function_spec_test.cpp
		src/runtime/core/function_spec.cpp
		src/runtime/core/module.cpp
		src/runtime/core/value.cpp
		src/runtime/core/color_value.cpp
		src/runtime/core/object.cpp
		src/runtime/core/list.cpp
		src/runtime/core/native_object.cpp
		src/runtime/core/function.cpp
		src/runtime/core/scope.cpp
		src/runtime/core/byte_buffer.cpp
	)
	target_include_directories(jls_function_spec_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_function_spec_unit PRIVATE OpenSSL::Crypto)
	add_test(NAME runtime_function_spec_unit COMMAND jls_function_spec_unit)
	add_test(
		NAME runtime_function_spec_integration
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/run_function_specs.ps1" -Jls
			$<TARGET_FILE:jls> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)
	set_tests_properties(
		runtime_function_spec_unit
		runtime_function_spec_integration
		PROPERTIES TIMEOUT 30
	)
	file(GLOB JLS_EXCEPTION_LEXER_SOURCES
		CONFIGURE_DEPENDS
		"src/frontend/lexer/*.cpp"
	)
	file(GLOB JLS_EXCEPTION_PARSER_SOURCES
		CONFIGURE_DEPENDS
		"src/frontend/parser/*.cpp"
	)
	list(APPEND JLS_EXCEPTION_PARSER_SOURCES
		"${CMAKE_CURRENT_SOURCE_DIR}/src/std/ui/ui_schema.cpp"
	)
	add_executable(jls_exception_parser_unit
		tests/unit/exception_parser_test.cpp
		${JLS_EXCEPTION_LEXER_SOURCES}
		${JLS_EXCEPTION_PARSER_SOURCES}
		src/frontend/ast/ast.cpp
		src/runtime/time/duration.cpp
		src/std/style/style_schema.cpp
		src/runtime/core/byte_buffer.cpp
		src/runtime/core/value.cpp
		src/runtime/core/color_value.cpp
		src/runtime/core/function_spec.cpp
		src/runtime/core/module.cpp
		src/runtime/core/object.cpp
		src/runtime/core/list.cpp
		src/runtime/core/native_object.cpp
		src/runtime/core/function.cpp
		src/runtime/core/scope.cpp
	)
	target_include_directories(jls_exception_parser_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_exception_parser_unit PRIVATE OpenSSL::Crypto)
	add_test(NAME runtime_exception_parser_unit COMMAND jls_exception_parser_unit)
	add_test(
		NAME runtime_exceptions_integration
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/run_exceptions.ps1" -Jls
			$<TARGET_FILE:jls> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)
	set_tests_properties(
		runtime_exception_parser_unit
		runtime_exceptions_integration
		PROPERTIES TIMEOUT 30
	)
	add_executable(jls_return_alias_parser_unit
		tests/unit/return_alias_parser_test.cpp
		${JLS_EXCEPTION_LEXER_SOURCES}
		${JLS_EXCEPTION_PARSER_SOURCES}
		src/frontend/ast/ast.cpp
		src/runtime/time/duration.cpp
		src/std/style/style_schema.cpp
		src/runtime/core/byte_buffer.cpp
		src/runtime/core/value.cpp
		src/runtime/core/color_value.cpp
		src/runtime/core/function_spec.cpp
		src/runtime/core/module.cpp
		src/runtime/core/object.cpp
		src/runtime/core/list.cpp
		src/runtime/core/native_object.cpp
		src/runtime/core/function.cpp
		src/runtime/core/scope.cpp
	)
	target_include_directories(jls_return_alias_parser_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_return_alias_parser_unit PRIVATE OpenSSL::Crypto)
	add_test(
		NAME runtime_return_alias_parser_unit
		COMMAND jls_return_alias_parser_unit
	)
	add_test(
		NAME runtime_return_bilingual_integration
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/run_return_bilingual.ps1" -Jls
			$<TARGET_FILE:jls> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)
	set_tests_properties(
		runtime_return_alias_parser_unit
		runtime_return_bilingual_integration
		PROPERTIES TIMEOUT 60
	)
	find_program(JLS_TEST_NODE NAMES node node.exe)
	if(JLS_TEST_NODE)
		add_test(
			NAME vscode_editor_input_real
			COMMAND "${JLS_TEST_NODE}"
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/editor/editor-input.test.js"
		)
		set_tests_properties(vscode_editor_input_real
			PROPERTIES
				ENVIRONMENT "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
				WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/vscode-extension"
				TIMEOUT 60
		)
	endif()

	foreach(whatsapp_case IN ITEMS link media)
		add_test(
			NAME whatsapp_${whatsapp_case}_real
			COMMAND $<TARGET_FILE:jls> --no-color run
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/whatsapp/whatsapp_${whatsapp_case}_real.jls"
		)
		set_tests_properties(whatsapp_${whatsapp_case}_real
			PROPERTIES
				WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
				TIMEOUT 30
		)
	endforeach()

	add_test(
		NAME official_library_missing_aliases
		COMMAND $<TARGET_FILE:jls> --no-color run
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e/runtime/library_aliases_missing.jls"
	)
	set_tests_properties(official_library_missing_aliases
		PROPERTIES
			WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
			PASS_REGULAR_EXPRESSION "MISSING_LIBRARY_ALIASES_OK"
	)
	add_test(
		NAME version_metadata_consistency
		COMMAND ${CMAKE_COMMAND} "-DSOURCE_DIRECTORY=${CMAKE_CURRENT_SOURCE_DIR}"
			"-DBUILD_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}"
			"-DJLS_EXECUTABLE=$<TARGET_FILE:jls>" -P
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/unit/version_metadata_test.cmake"
	)
	set_tests_properties(version_metadata_consistency PROPERTIES TIMEOUT 30)
	add_executable(jls_bytes_unit
		tests/unit/byte_buffer_test.cpp
		src/runtime/core/byte_buffer.cpp
		src/runtime/core/value.cpp
		src/runtime/core/color_value.cpp
		src/runtime/core/function_spec.cpp
		src/runtime/core/module.cpp
		src/runtime/core/object.cpp
		src/runtime/core/list.cpp
		src/runtime/core/native_object.cpp
		src/runtime/core/function.cpp
		src/runtime/core/scope.cpp
	)
	target_include_directories(jls_bytes_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_bytes_unit PRIVATE OpenSSL::Crypto)
	add_test(NAME runtime_bytes_unit COMMAND jls_bytes_unit)
	add_executable(jls_ui_style_sheet_unit
		tests/unit/ui_style_sheet_test.cpp
		src/std/style/style_sheet.cpp
		src/std/style/style_registry.cpp
		src/std/style/style_object.cpp
		src/std/style/style_schema.cpp
		src/std/style/style_module.cpp
		src/std/ui/ui_schema.cpp
		src/std/style/style_metadata.cpp
		src/std/style/style_effect_registry.cpp
		src/std/style/terminal_style_renderer.cpp
		src/runtime/core/byte_buffer.cpp
		src/runtime/core/value.cpp
		src/runtime/core/color_value.cpp
		src/runtime/core/function_spec.cpp
		src/runtime/core/module.cpp
		src/runtime/core/object.cpp
		src/runtime/core/list.cpp
		src/runtime/core/native_object.cpp
		src/runtime/core/function.cpp
		src/runtime/core/scope.cpp
	)
	target_include_directories(jls_ui_style_sheet_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_ui_style_sheet_unit PRIVATE OpenSSL::Crypto)
	add_test(NAME ui_style_sheet_unit COMMAND jls_ui_style_sheet_unit)
	get_target_property(JLS_UI_TEST_SOURCES jls_ui_style_sheet_unit SOURCES)
	list(REMOVE_ITEM JLS_UI_TEST_SOURCES tests/unit/ui_style_sheet_test.cpp)
	add_executable(jls_ui_viewport_unit
		tests/unit/ui_viewport_test.cpp
		${JLS_UI_TEST_SOURCES}
		src/std/ui/ui_document.cpp
		src/std/ui/ui_defaults.cpp
		src/std/ui/ui_layout.cpp
		src/std/ui/ui_viewport.cpp
		src/std/ui/ui_device.cpp
		src/std/ui/ui_preview_layout.cpp
	)
	target_include_directories(jls_ui_viewport_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_ui_viewport_unit PRIVATE OpenSSL::Crypto)
	add_test(NAME ui_viewport_unit COMMAND jls_ui_viewport_unit)
	add_test(
		NAME runtime_bytes_integration
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/run_bytes.ps1" -Jls
			$<TARGET_FILE:jls> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)
	set_tests_properties(
		runtime_bytes_unit
		runtime_bytes_integration
		PROPERTIES TIMEOUT 30
	)
	add_test(
		NAME runtime_bytes_network
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/run_bytes_network.ps1" -Jls
			$<TARGET_FILE:jls> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)
	set_tests_properties(runtime_bytes_network PROPERTIES TIMEOUT 45)
	add_executable(jls_scope_lifetime_unit
		tests/unit/scope_lifetime_test.cpp
		src/runtime/core/byte_buffer.cpp
		src/runtime/core/value.cpp
		src/runtime/core/color_value.cpp
		src/runtime/core/function_spec.cpp
		src/runtime/core/module.cpp
		src/runtime/core/object.cpp
		src/runtime/core/list.cpp
		src/runtime/core/native_object.cpp
		src/runtime/core/function.cpp
		src/runtime/core/scope.cpp
	)
	target_include_directories(jls_scope_lifetime_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_scope_lifetime_unit PRIVATE OpenSSL::Crypto)
	add_test(NAME runtime_scope_lifetime_unit COMMAND jls_scope_lifetime_unit)
	get_target_property(JLS_FILE_CORE_SOURCES jls_scope_lifetime_unit SOURCES)
	list(REMOVE_ITEM JLS_FILE_CORE_SOURCES tests/unit/scope_lifetime_test.cpp)
	add_executable(jls_collections_transaction_unit
		tests/unit/collections_transaction_test.cpp
		${JLS_FILE_CORE_SOURCES}
		src/runtime/collections/collection_methods.cpp
		src/runtime/collections/list_methods.cpp
		src/runtime/collections/object_methods.cpp
		src/runtime/text/string_core.cpp
		src/runtime/text/string_methods.cpp
		src/runtime/text/string_operations.cpp
	)
	target_include_directories(jls_collections_transaction_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_collections_transaction_unit PRIVATE OpenSSL::Crypto)
	add_test(
		NAME runtime_collections_transaction_unit
		COMMAND jls_collections_transaction_unit
	)
	file(GLOB_RECURSE JLS_CALC_ENGINE_SOURCES
		CONFIGURE_DEPENDS
		"src/std/calc/*.cpp"
	)
	add_executable(jls_calc_metadata_unit
		tests/unit/calc_metadata_test.cpp
		${JLS_FILE_CORE_SOURCES}
		${JLS_CALC_ENGINE_SOURCES}
		src/runtime/math/native_math.cpp
		src/std/console/console.cpp
		src/application/cli/console_win32.cpp
	)
	target_include_directories(jls_calc_metadata_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_calc_metadata_unit
		PRIVATE
			OpenSSL::Crypto
			Threads::Threads
	)
	if(WIN32)
		target_link_libraries(jls_calc_metadata_unit PRIVATE shell32)
	endif()
	add_test(NAME runtime_calc_metadata_unit COMMAND jls_calc_metadata_unit)
	add_executable(jls_libraries_part6_unit
		tests/unit/libraries_part6_test.cpp
		${JLS_FILE_CORE_SOURCES}
		src/std/crypto/crypto_module.cpp
		src/std/crypto/password_hash.cpp
		src/std/compress/archive_service.cpp
		src/std/compress/gzip_codec.cpp
		src/std/xml/xml_module.cpp
		src/runtime/files/file_service.cpp
		src/runtime/files/file_platform.cpp
		src/runtime/security/permission_broker.cpp
		src/runtime/text/string_core.cpp
		src/runtime/time/time_runtime.cpp
		src/runtime/time/civil_time.cpp
	)
	target_include_directories(jls_libraries_part6_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_libraries_part6_unit
		PRIVATE
			OpenSSL::Crypto
			LibArchive::LibArchive
			ZLIB::ZLIB
			Threads::Threads
	)
	add_test(NAME runtime_libraries_part6_unit COMMAND jls_libraries_part6_unit)
	set_tests_properties(runtime_libraries_part6_unit PROPERTIES TIMEOUT 60)
	add_executable(jls_adb_fixture tests/helpers/adb_fixture.cpp)
	target_link_libraries(jls_adb_fixture PRIVATE Threads::Threads)
	set_target_properties(jls_adb_fixture
		PROPERTIES
			CXX_STANDARD 17
			CXX_STANDARD_REQUIRED ON
			CXX_EXTENSIONS OFF
	)
	add_executable(jls_libraries_part7_8_unit
		tests/unit/libraries_part7_8_test.cpp
		${JLS_FILE_CORE_SOURCES}
		src/std/thread/thread_task.cpp
		src/std/thread/thread_executor.cpp
		src/std/database/sql_integer.cpp
		src/std/log/log_module.cpp
		src/std/log/log_safety.cpp
		src/runtime/files/file_service.cpp
		src/runtime/files/file_platform.cpp
		src/runtime/security/permission_broker.cpp
		src/runtime/text/string_core.cpp
		src/runtime/time/time_runtime.cpp
		src/runtime/time/civil_time.cpp
	)
	target_include_directories(jls_libraries_part7_8_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_libraries_part7_8_unit
		PRIVATE
			OpenSSL::Crypto
			Threads::Threads
	)
	add_test(
		NAME runtime_libraries_part7_8_unit
		COMMAND ${CMAKE_COMMAND} -E env "JLS_MAX_THREADS=2"
			$<TARGET_FILE:jls_libraries_part7_8_unit>
	)
	set_tests_properties(runtime_libraries_part7_8_unit PROPERTIES TIMEOUT 60)
	add_executable(jls_libraries_3_4_unit
		tests/unit/libraries_3_4_test.cpp
		${JLS_FILE_CORE_SOURCES}
		src/platform/external_process.cpp
		src/runtime/time/civil_time.cpp
		src/runtime/time/time_runtime.cpp
		src/std/json/json_parser.cpp
		src/std/json/json_format.cpp
		src/runtime/collections/collection_methods.cpp
		src/runtime/collections/list_methods.cpp
		src/runtime/collections/object_methods.cpp
		src/runtime/text/string_core.cpp
		src/runtime/text/string_methods.cpp
		src/runtime/text/string_operations.cpp
	)
	target_include_directories(jls_libraries_3_4_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_libraries_3_4_unit
		PRIVATE
			OpenSSL::Crypto
			Threads::Threads
	)
	add_test(NAME runtime_libraries_3_4_unit COMMAND jls_libraries_3_4_unit)
	set_tests_properties(runtime_libraries_3_4_unit PROPERTIES TIMEOUT 30)
	add_executable(jls_file_security_unit
		tests/unit/file_security_test.cpp
		${JLS_FILE_CORE_SOURCES}
		src/runtime/files/file_service.cpp
		src/runtime/files/file_platform.cpp
		src/runtime/files/file_core_module.cpp
		src/runtime/security/permission_broker.cpp
		src/runtime/text/string_core.cpp
		src/runtime/time/civil_time.cpp
	)
	target_include_directories(jls_file_security_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_file_security_unit PRIVATE OpenSSL::Crypto Threads::Threads)
	add_test(NAME runtime_file_security_unit COMMAND jls_file_security_unit)
	set_tests_properties(runtime_file_security_unit PROPERTIES TIMEOUT 30)
	add_executable(jls_tool_workspace_unit
		tests/unit/tool_workspace_test.cpp
		${JLS_FILE_CORE_SOURCES}
		src/application/ai/tools/tool_manager.cpp
		src/application/ai/process_runner.cpp
		src/std/json/json_parser.cpp
		src/runtime/security/permission_broker.cpp
	)
	target_include_directories(jls_tool_workspace_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_tool_workspace_unit PRIVATE OpenSSL::Crypto)
	add_test(NAME tool_workspace_security_unit COMMAND jls_tool_workspace_unit)
	set_tests_properties(tool_workspace_security_unit PROPERTIES TIMEOUT 30)
	add_executable(jls_whatsapp_chat_unit
		tests/unit/whatsapp_chat_test.cpp
		${JLS_FILE_CORE_SOURCES}
		src/std/whatsapp/whatsapp_link.cpp
		src/platform/external_url.cpp
	)
	target_include_directories(jls_whatsapp_chat_unit
		PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
	)
	target_link_libraries(jls_whatsapp_chat_unit PRIVATE OpenSSL::Crypto)
	if(WIN32)
		target_link_libraries(jls_whatsapp_chat_unit PRIVATE shell32)
	endif()
	add_test(NAME whatsapp_chat_mock COMMAND jls_whatsapp_chat_unit)
	set_tests_properties(whatsapp_chat_mock PROPERTIES TIMEOUT 30)
	if(WIN32)
		add_executable(jls_ui_bitmap_unit
			tests/unit/ui_bitmap_test.cpp
			src/std/ui/ui_bitmap.cpp
		)
		target_include_directories(jls_ui_bitmap_unit
			PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
		)
		target_include_directories(jls_ui_bitmap_unit SYSTEM
			PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb"
		)
		add_test(
			NAME ui_bitmap_decoder_real
			COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_ui_bitmap.ps1" -Decoder
				$<TARGET_FILE:jls_ui_bitmap_unit> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
		)
		set_tests_properties(ui_bitmap_decoder_real PROPERTIES TIMEOUT 30)
	endif()
	if(Python3_Interpreter_FOUND)
		add_test(
			NAME runtime_official_contracts
			COMMAND ${CMAKE_COMMAND} -E env "JLS_EXECUTABLE=$<TARGET_FILE:jls>"
				"JLS_NO_UPDATE_CHECK=1" "PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_official_contracts.py"
		)
		set_tests_properties(runtime_official_contracts PROPERTIES TIMEOUT 120)
		if(JLS_METADATA_NODE)
			add_test(
				NAME whatsapp_adapter_contracts
				COMMAND "${JLS_METADATA_NODE}" --test
					"${CMAKE_CURRENT_SOURCE_DIR}/tests/whatsapp/adapter.test.mjs"
			)
			set_tests_properties(whatsapp_adapter_contracts PROPERTIES TIMEOUT 30)
		endif()
		add_test(
			NAME runtime_foundation_variables
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"JLS_NO_UPDATE_CHECK=1" "PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_foundation_variables.py"
		)
		set_tests_properties(runtime_foundation_variables PROPERTIES TIMEOUT 60)
		add_test(
			NAME runtime_foundation_run
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"JLS_NO_UPDATE_CHECK=1" "PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_foundation_run.py"
		)
		set_tests_properties(runtime_foundation_run PROPERTIES TIMEOUT 120)
		add_test(
			NAME runtime_foundation_colors
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"JLS_NO_UPDATE_CHECK=1" "PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_foundation_colors.py"
		)
		set_tests_properties(runtime_foundation_colors PROPERTIES TIMEOUT 60)
		if(WIN32)
			add_test(
				NAME ui_foundation_preview_real
				COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
					"JLS_NO_UPDATE_CHECK=1" "PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
					"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_foundation_preview.py"
			)
			set_tests_properties(ui_foundation_preview_real PROPERTIES TIMEOUT 90)
		endif()
		add_test(
			NAME official_examples_parse
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"JLS_NO_UPDATE_CHECK=1" "PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_examples.py"
		)
		set_tests_properties(official_examples_parse PROPERTIES TIMEOUT 120)
		add_test(
			NAME runtime_stabilization
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"JLS_NO_UPDATE_CHECK=1" "PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_stabilization.py"
		)
		set_tests_properties(runtime_stabilization PROPERTIES TIMEOUT 120)
		add_test(
			NAME runtime_libraries_3_4
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"JLS_NO_UPDATE_CHECK=1" "PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_libraries_3_4.py"
		)
		set_tests_properties(runtime_libraries_3_4 PROPERTIES TIMEOUT 180)
		add_test(
			NAME runtime_libraries_part6
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"JLS_NO_UPDATE_CHECK=1" "PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_libraries_part6.py"
		)
		set_tests_properties(runtime_libraries_part6 PROPERTIES TIMEOUT 180)
		add_test(
			NAME runtime_libraries_part7_8
			COMMAND ${CMAKE_COMMAND} -E env "JLS_TEST_EXE=$<TARGET_FILE:jls>"
				"JLS_TEST_ADB=$<TARGET_FILE:jls_adb_fixture>" "JLS_NO_UPDATE_CHECK=1"
				"PYTHONIOENCODING=utf-8" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_libraries_part7_8.py"
		)
		set_tests_properties(runtime_libraries_part7_8 PROPERTIES TIMEOUT 180)
	endif()

	add_test(
		NAME runtime_scope_lifetime_integration
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/run_scope_lifetime.ps1" -Jls
			$<TARGET_FILE:jls> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
	)
	set_tests_properties(
		runtime_scope_lifetime_unit
		runtime_scope_lifetime_integration
		PROPERTIES TIMEOUT 30
	)
endif()

include(cmake/ui_web_tests.cmake)
if(JLS_BUILD_TESTS AND Python3_Interpreter_FOUND)
	add_test(
		NAME native_core_flow_v1
		COMMAND ${CMAKE_COMMAND} -E env "PYTHONIOENCODING=utf-8"
			"JLS_TEST_EXE=$<TARGET_FILE:jls>" ${Python3_EXECUTABLE} -B
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_native_core_flow.py"
	)
	set_tests_properties(native_core_flow_v1 PROPERTIES TIMEOUT 90)
	foreach(suite
		IN
		ITEMS
		calc_engine
		calc_engine_v2
		collections_v2
		creative_runtime
	)
		add_test(
			NAME runtime_${suite}
			COMMAND ${CMAKE_COMMAND} -E env "PYTHONIOENCODING=utf-8"
				"JLS_TEST_EXE=$<TARGET_FILE:jls>" ${Python3_EXECUTABLE} -B
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_${suite}.py"
		)
		set_tests_properties(runtime_${suite} PROPERTIES TIMEOUT 90)
	endforeach()
	add_test(
		NAME developer_engine_v1
		COMMAND ${CMAKE_COMMAND} -E env "PYTHONIOENCODING=utf-8"
			"JLS_TEST_EXE=$<TARGET_FILE:jls>" "JLS_NO_UPDATE_CHECK=1"
			${Python3_EXECUTABLE} -B
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime/test_developer_engine_v1.py"
	)
	set_tests_properties(developer_engine_v1 PROPERTIES TIMEOUT 180)
	add_test(
		NAME runtime_private_distribution
		COMMAND ${CMAKE_COMMAND} -E env "PYTHONIOENCODING=utf-8"
			"JLS_TEST_EXE=$<TARGET_FILE:jls>" ${Python3_EXECUTABLE} -B
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/distribution/test_distribution.py"
	)
	set_tests_properties(runtime_private_distribution PROPERTIES TIMEOUT 180)
endif()
