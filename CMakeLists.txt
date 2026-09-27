cmake_minimum_required(VERSION 3.20)

# Fonte unica de verdade da versao: installer/version.json.
# Qualquer alteracao nesse arquivo obriga o CMake a reconfigurar e
# regenerar generated/jls_version.hpp, reconstruindo o jls.exe.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/installer/version.json" JLS_VERSION_JSON)
string(JSON JLS_VERSION GET "${JLS_VERSION_JSON}" version)
string(JSON JLS_BUILD GET "${JLS_VERSION_JSON}" build)
string(JSON JLS_PUBLISHER GET "${JLS_VERSION_JSON}" publisher)
string(JSON JLS_WEBSITE GET "${JLS_VERSION_JSON}" website)
string(JSON JLS_UPDATE_MANIFEST_URL GET "${JLS_VERSION_JSON}" updateManifest)
project(JLScript VERSION ${JLS_VERSION})

option(JLS_BUILD_TESTS "Compila e registra os testes da JLScript" ON)
option(JLS_ENABLE_HARDENING "Habilita protecoes compativeis do compilador e linker" ON)
option(JLS_ENABLE_SANITIZERS "Habilita ASan/UBSan em builds de desenvolvimento" OFF)
option(JLS_WARNINGS_AS_ERRORS "Trata warnings do codigo JLScript como erros" OFF)
option(JLS_ENABLE_PHYSICAL_ADB_TESTS "Executa testes que dependem de um ADB/dispositivo real" OFF)

if(JLS_BUILD_TESTS)
    set(BUILD_TESTING ON CACHE BOOL "CTest" FORCE)
else()
    set(BUILD_TESTING OFF CACHE BOOL "CTest" FORCE)
endif()

set_property(
    DIRECTORY
    APPEND
    PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/installer/version.json"
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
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
    "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/jls_version.hpp.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/jls_version.hpp"
    @ONLY
)


# GLOB com CONFIGURE_DEPENDS: o CMake reconfigura automaticamente quando
# arquivos .cpp sao adicionados ou removidos de src/. Assim o jls.exe nunca
# carrega implementacao antiga nem ignora codigo novo.
file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    src/*.cpp
)

if(WIN32)
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/installer/windows/jls-version.rc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/generated/jls-version.rc"
        @ONLY)
    list(APPEND SOURCES "${CMAKE_CURRENT_BINARY_DIR}/generated/jls-version.rc")
endif()


add_executable(
    jls
    ${SOURCES}
)

if(MSVC)
    target_compile_options(jls PRIVATE /W4 /permissive- /utf-8)
    if(JLS_WARNINGS_AS_ERRORS)
        target_compile_options(jls PRIVATE /WX)
    endif()
    if(JLS_ENABLE_HARDENING)
        target_compile_options(jls PRIVATE /GS /guard:cf)
        target_link_options(jls PRIVATE /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA /guard:cf)
    endif()
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(jls PRIVATE -Wall -Wextra -Wpedantic)
    if(JLS_WARNINGS_AS_ERRORS)
        target_compile_options(jls PRIVATE -Werror)
    endif()
    if(JLS_ENABLE_HARDENING)
        target_compile_options(jls PRIVATE -fstack-protector-strong)
        if(MINGW)
            target_link_options(jls PRIVATE -Wl,--dynamicbase -Wl,--nxcompat -Wl,--high-entropy-va)
        else()
            target_compile_options(jls PRIVATE -fPIE)
            target_link_options(jls PRIVATE -pie -Wl,-z,relro,-z,now)
        endif()
    endif()
    if(JLS_ENABLE_SANITIZERS)
        if(MINGW)
            message(FATAL_ERROR "JLS_ENABLE_SANITIZERS requer Clang/GCC com runtime ASan/UBSan disponivel; o pacote MinGW de release nao deve usar sanitizers.")
        endif()
        target_compile_options(jls PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(jls PRIVATE -fsanitize=address,undefined)
    endif()
endif()

add_library(jls_sqlite STATIC third_party/sqlite/sqlite-amalgamation-3530400/sqlite3.c)
target_include_directories(jls_sqlite PUBLIC third_party/sqlite/sqlite-amalgamation-3530400)
target_compile_definitions(jls_sqlite PRIVATE SQLITE_THREADSAFE=1 SQLITE_OMIT_LOAD_EXTENSION)
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
    # Warning conhecido dentro do amalgamation upstream, nao no codigo JLScript.
    target_compile_options(jls_sqlite PRIVATE -Wno-stringop-overread)
endif()
target_link_libraries(jls PRIVATE jls_sqlite)

find_package(OpenSSL REQUIRED)
target_link_libraries(jls PRIVATE OpenSSL::Crypto)
find_package(LibArchive REQUIRED)
target_link_libraries(jls PRIVATE LibArchive::LibArchive)
find_package(CURL REQUIRED)
target_link_libraries(jls PRIVATE CURL::libcurl)
if(WIN32)
    # Os targets importados do MSYS2 apontam para bibliotecas de importacao
    # (*.dll.a), nao para as DLLs carregadas em tempo de execucao. Mantemos o
    # pacote Windows autocontido ao lado do jls.exe e falhamos na configuracao
    # se a toolchain nao possuir alguma dependencia obrigatoria.
    get_filename_component(JLS_TOOLCHAIN_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(JLS_WINDOWS_RUNTIME_DLLS
        libgcc_s_seh-1.dll
        libwinpthread-1.dll
        libstdc++-6.dll
        libarchive-13.dll
        libcrypto-3-x64.dll
        libcurl-4.dll
        libb2-1.dll
        libbz2-1.dll
        libexpat-1.dll
        libiconv-2.dll
        liblz4.dll
        liblzma-5.dll
        zlib1.dll
        libzstd.dll
        libbrotlidec.dll
        libbrotlicommon.dll
        libidn2-0.dll
        libintl-8.dll
        libnghttp2-14.dll
        libnghttp3-9.dll
        libngtcp2-16.dll
        libngtcp2_crypto_ossl-0.dll
        libpsl-5.dll
        libssh2-1.dll
        libssl-3-x64.dll
        libunistring-5.dll
    )
    foreach(JLS_RUNTIME_DLL_NAME IN LISTS JLS_WINDOWS_RUNTIME_DLLS)
        string(MAKE_C_IDENTIFIER "${JLS_RUNTIME_DLL_NAME}" JLS_RUNTIME_DLL_ID)
        find_file(JLS_RUNTIME_DLL_${JLS_RUNTIME_DLL_ID}
            NAMES "${JLS_RUNTIME_DLL_NAME}"
            PATHS "${JLS_TOOLCHAIN_BIN}"
            NO_DEFAULT_PATH
            REQUIRED)
        add_custom_command(TARGET jls POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${JLS_RUNTIME_DLL_${JLS_RUNTIME_DLL_ID}}" $<TARGET_FILE_DIR:jls>
            VERBATIM)
    endforeach()
endif()


target_include_directories(
    jls
    PRIVATE
    src
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)
target_include_directories(jls SYSTEM PRIVATE third_party/stb)

if(WIN32)
    target_link_libraries(jls PRIVATE winhttp wininet bcrypt wintrust crypt32 ws2_32 iphlpapi shell32 user32 gdi32 comctl32 winmm)
endif()

include(CTest)
if(BUILD_TESTING)
    add_test(NAME connector_tcp_loopback_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_tcp_integration.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/internal_connector_tcp_loopback_test.jls"
            -Port 38471
            -Expected "connected[\\s\\S]*tcp[\\s\\S]*127\\.0\\.0\\.1[\\s\\S]*38471[\\s\\S]*true[\\s\\S]*disconnected")

    add_test(NAME mobile_rejects_generic_tcp
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_tcp_integration.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/internal_mobile_tcp_incompatible_error.jls"
            -Port 38472
            -Expected "TCP gen[\\s\\S]*identifica um celular")

    add_test(NAME connector_tcp_refused
        COMMAND $<TARGET_FILE:jls> run "${CMAKE_CURRENT_SOURCE_DIR}/tests/connector_tcp_refused_test.jls")
    set_tests_properties(connector_tcp_refused PROPERTIES PASS_REGULAR_EXPRESSION "tcp")

    if(JLS_ENABLE_PHYSICAL_ADB_TESTS)
        add_test(NAME connector_adb_devices_real
            COMMAND $<TARGET_FILE:jls> run "${CMAKE_CURRENT_SOURCE_DIR}/tests/connector_adb_devices_test.jls")
        set_tests_properties(connector_adb_devices_real PROPERTIES
            PASS_REGULAR_EXPRESSION "\\["
            TIMEOUT 20)
    endif()

    add_test(NAME connector_adb_refused_real
        COMMAND $<TARGET_FILE:jls> run "${CMAKE_CURRENT_SOURCE_DIR}/tests/connector_adb_refused_test.jls")
    set_tests_properties(connector_adb_refused_real PROPERTIES PASS_REGULAR_EXPRESSION "timeout|error")

    add_test(NAME connector_adb_missing
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/connector_adb_missing_error.jls"
            -AdbPath "${CMAKE_CURRENT_SOURCE_DIR}/tests/adb-does-not-exist.exe"
            -Expected "ADB não encontrado")

    add_test(NAME connector_adb_validation
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/connector_adb_validation_error.jls"
            -Expected "IPv4 inválido")

    add_test(NAME connector_adb_pair_validation
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/connector_adb_pair_validation_error.jls"
            -Expected "6 dígitos")

    add_test(NAME connector_bluetooth_discovery
        COMMAND $<TARGET_FILE:jls> run "${CMAKE_CURRENT_SOURCE_DIR}/tests/connector_bluetooth_list_test.jls")

    add_test(NAME named_arguments_runtime
        COMMAND $<TARGET_FILE:jls> run "${CMAKE_CURRENT_SOURCE_DIR}/tests/named_arguments_test.jls")
    set_tests_properties(named_arguments_runtime PROPERTIES
        PASS_REGULAR_EXPRESSION "2000 ms")

    add_test(NAME connector_named_timeout_real
        COMMAND $<TARGET_FILE:jls> run "${CMAKE_CURRENT_SOURCE_DIR}/tests/connector_named_timeout_test.jls")
    set_tests_properties(connector_named_timeout_real PROPERTIES PASS_REGULAR_EXPRESSION "adb")

    add_test(NAME connector_all_named_real
        COMMAND $<TARGET_FILE:jls> run "${CMAKE_CURRENT_SOURCE_DIR}/tests/connector_named_all_test.jls")
    set_tests_properties(connector_all_named_real PROPERTIES PASS_REGULAR_EXPRESSION "127.0.0.1")

    foreach(named_error_case IN ITEMS duplicate after_named unknown twice required)
        add_test(NAME named_argument_${named_error_case}
            COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
                -Jls $<TARGET_FILE:jls>
                -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/named_argument_${named_error_case}_error.jls"
                -Expected "ArgumentError")
    endforeach()

    add_test(NAME language_cleanup_runtime
        COMMAND $<TARGET_FILE:jls> run "${CMAKE_CURRENT_SOURCE_DIR}/tests/language_cleanup_test.jls")
    set_tests_properties(language_cleanup_runtime PROPERTIES PASS_REGULAR_EXPRESSION "https://example.com")

    add_test(NAME import_alias_runtime
        COMMAND $<TARGET_FILE:jls> run "${CMAKE_CURRENT_SOURCE_DIR}/tests/import_alias_test.jls")
    set_tests_properties(import_alias_runtime PROPERTIES PASS_REGULAR_EXPRESSION "9")

    add_test(NAME package_external_manifest
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_package_manifest_test.ps1"
            -Jls $<TARGET_FILE:jls>
            -WorkDir "${CMAKE_CURRENT_BINARY_DIR}/package-test")

    add_test(NAME http_server_lifecycle
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_http_lifetime_test.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/http_lifetime_shutdown_server.jls"
            -Port 39201)

    add_test(NAME http_api_express_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_http_api_express_test.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/http_api_express_server.jls"
            -Port 39202)

    add_test(NAME whatsapp_cloud_api_real
        COMMAND $<TARGET_FILE:jls> run "${CMAKE_CURRENT_SOURCE_DIR}/tests/whatsapp_cloud_api_real.jls")
    set_tests_properties(whatsapp_cloud_api_real PROPERTIES
        PASS_REGULAR_EXPRESSION "200[\r\n]+true[\r\n]+.*Bearer token-de-teste.*messaging_product.*whatsapp.*phoneNumberId.*phone-123")

    add_test(NAME phase1_official_modules
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_phase1_modules.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/phase1.test.jls"
            -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME file_missing_diagnostic
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/file_missing_error.jls"
            -Expected "JL005")

    add_test(NAME database_sqlite_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_database_module.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/database.test.jls"
            -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME crypto_real
        COMMAND $<TARGET_FILE:jls> --no-color run "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/crypto.test.jls")
    set_tests_properties(crypto_real PROPERTIES PASS_REGULAR_EXPRESSION "abed27b9655ce8663ffd772a4aa6b7a3bf4bb66a81109253568caa2c190b1148")

    add_test(NAME crypto_aes_authentication
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/crypto_auth_error.jls"
            -Expected "JL010")

    add_test(NAME compress_real_and_zip_slip
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_compress_module.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/compress.test.jls"
            -MaliciousFixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/compress_zip_slip_error.jls"
            -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME xml_real_and_xxe_protection
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_xml_module.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/xml.test.jls"
            -UnsafeFixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/xml_xxe_error.jls"
            -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME process_real
        COMMAND $<TARGET_FILE:jls> --no-color run "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/process.test.jls")
    set_tests_properties(process_real PROPERTIES PASS_REGULAR_EXPRESSION "erro-processo")

    add_test(NAME net_tcp_loopback_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_net_module.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/net_server.test.jls"
            -Port 39451)

    add_test(NAME thread_isolated_parallel_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_thread_module.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/thread.test.jls")

    add_test(NAME test_module_and_cli_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_test_module_cli.ps1"
            -Jls $<TARGET_FILE:jls>
            -PassFixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/test_pass_fixture.jls"
            -FailFixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/test_fail_fixture.jls"
            -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}")
    set_tests_properties(test_module_and_cli_real PROPERTIES RESOURCE_LOCK jls_test_discovery)

    add_test(NAME cli_application_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_cli_module.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/cli.test.jls")

    add_test(NAME email_smtp_local_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_email_module.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/email.test.jls"
            -ServerScript "${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/smtp_test_server.ps1"
            -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
            -Port 39461)

    add_test(NAME image_png_jpeg_bmp_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_image_module.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/image.test.jls"
            -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME audio_wav_pcm_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_audio_module.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/audio.test.jls"
            -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}")

    if(WIN32)
        add_test(NAME audio_windows_playback_real
            COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e/audio/run.ps1"
                -Jls $<TARGET_FILE:jls>
                -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()

    add_test(NAME official_all_libraries_smoke
        COMMAND $<TARGET_FILE:jls> --no-color test)
    set_tests_properties(official_all_libraries_smoke PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        PASS_REGULAR_EXPRESSION "10 testes passaram[\r\n]+0 falharam"
        RESOURCE_LOCK jls_test_discovery)

    add_test(NAME style_runtime
        COMMAND $<TARGET_FILE:jls> --no-color run "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/style.test.jls")
    set_tests_properties(style_runtime PROPERTIES PASS_REGULAR_EXPRESSION "STYLE_OK")
    add_test(NAME style_operator_disambiguation
        COMMAND $<TARGET_FILE:jls> --no-color run "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/style_operator_disambiguation.jls")
    set_tests_properties(style_operator_disambiguation PROPERTIES PASS_REGULAR_EXPRESSION "2[\r\n]+16")

    add_test(NAME ui_configuration
        COMMAND $<TARGET_FILE:jls> --no-color run "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui_configuration.jls")
    set_tests_properties(ui_configuration PROPERTIES PASS_REGULAR_EXPRESSION "UI_CONFIG_OK")
    add_test(NAME ui_invalid_element
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui_invalid_element.jls"
            -Expected "JL901")
    add_test(NAME ui_invalid_style
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui_invalid_style.jls"
            -Expected "JL802")
    if(WIN32)
        add_test(NAME ui_native_window
            COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_ui_window.ps1"
                -Jls $<TARGET_FILE:jls>
                -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui_window.jls")
        add_test(NAME ui_v2_native_window
            COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_ui_v2_window.ps1"
                -Jls $<TARGET_FILE:jls>
                -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui_v2_window.jls")
        add_test(NAME ui_device_preview_real
            COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_ui_preview.ps1"
                -Jls $<TARGET_FILE:jls>
                -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui_preview_window.jls")
        add_test(NAME ui_v3_components_real
            COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_ui_v3_components.ps1"
                -Jls $<TARGET_FILE:jls>
                -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui_v3_components.jls")
    endif()
    foreach(ui_v2_fixture IN ITEMS ui_v2_configuration ui_v2_pt_configuration ui_v2_table_configuration ui_v2_units ui_v2_elements)
        add_test(NAME ${ui_v2_fixture}
            COMMAND $<TARGET_FILE:jls> --no-color run "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/${ui_v2_fixture}.jls")
        set_tests_properties(${ui_v2_fixture} PROPERTIES PASS_REGULAR_EXPRESSION "UI_V2_.*OK")
    endforeach()
    foreach(ui_device_fixture IN ITEMS ui_device_metadata ui_device_metadata_en)
        add_test(NAME ${ui_device_fixture}
            COMMAND $<TARGET_FILE:jls> --no-color run "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/${ui_device_fixture}.jls")
        set_tests_properties(${ui_device_fixture} PROPERTIES PASS_REGULAR_EXPRESSION "UI_DEVICE_.*_OK")
    endforeach()
    add_test(NAME cli_targets_real COMMAND $<TARGET_FILE:jls> --no-color targets)
    set_tests_properties(cli_targets_real PROPERTIES PASS_REGULAR_EXPRESSION "Available JLScript targets")
    add_test(NAME cli_doctor_android_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_doctor_target.ps1"
            -Jls $<TARGET_FILE:jls> -Target android)
    add_test(NAME windows_target_build_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_windows_target_build.ps1"
            -Jls $<TARGET_FILE:jls> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME create_app_build_clean_real
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_create_app.ps1"
            -Jls $<TARGET_FILE:jls> -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME ui_v2_invalid_attribute
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui_v2_invalid_attribute.jls"
            -Expected "JL905")
    add_test(NAME ui_v2_invalid_unit
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui_v2_invalid_unit.jls"
            -Expected "JL803")

    add_test(NAME style_alias_runtime
        COMMAND $<TARGET_FILE:jls> --no-color run "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/style_alias.jls")
    set_tests_properties(style_alias_runtime PROPERTIES PASS_REGULAR_EXPRESSION "#ff0000[\r\n]+10[\r\n]+false")

    add_test(NAME style_invalid_property
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/style_invalid_property.jls"
            -Expected "JL801")

    add_test(NAME style_invalid_value
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/style_invalid_value.jls"
            -Expected "JL802")

    foreach(style_error IN ITEMS style_invalid_hex style_invalid_transition style_invalid_dimension)
        add_test(NAME ${style_error}
            COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
                -Jls $<TARGET_FILE:jls>
                -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/${style_error}.jls"
                -Expected "JL802")
    endforeach()

    add_test(NAME compiler_and_bytecode_modes
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_build_modes.ps1"
            -Jls $<TARGET_FILE:jls>
            -SimpleFixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/native_build_simple.jls"
            -ModuleFixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/audio.test.jls"
            -StyleFixture "${CMAKE_CURRENT_SOURCE_DIR}/examples/style_basico.jls"
            -UiFixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui_v2_window.jls"
            -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME compiler_language_kit_e2e
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_language_kit.ps1"
            -Jls $<TARGET_FILE:jls>
            -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME selfhost_source_info_real
        COMMAND $<TARGET_FILE:jls> --no-color selfhost test)
    set_tests_properties(selfhost_source_info_real PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        PASS_REGULAR_EXPRESSION "SELFHOST_SOURCE_INFO")

    foreach(legacy_case IN ITEMS importa importe usar apelido api_declaration lista_declaration info_dsl class_pack module_alias)
        add_test(NAME legacy_${legacy_case}_rejected
            COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_failure.ps1"
                -Jls $<TARGET_FILE:jls>
                -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/legacy_${legacy_case}_error.jls"
                -Expected "JL003|JL002")
    endforeach()

    add_test(NAME security_parser_limits
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/security/run_parser_limits.ps1"
            -Jls $<TARGET_FILE:jls>)
    add_test(NAME security_bytecode_validation
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/security/run_bytecode_validation.ps1"
            -Jls $<TARGET_FILE:jls>)
    add_test(NAME security_update_manifest
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/security/run_update_manifest_validation.ps1"
            -Jls $<TARGET_FILE:jls>)

    add_test(NAME professional_cli_and_repl
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_professional_cli.ps1"
            -Jls $<TARGET_FILE:jls>
            -ProjectRoot "${CMAKE_CURRENT_SOURCE_DIR}"
            -WorkDir "${CMAKE_CURRENT_BINARY_DIR}/professional-cli-test")
    add_test(NAME cli_cmd_unicode_path
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_cmd_compat.ps1"
            -Batch "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_cmd_compat.cmd"
            -Jls $<TARGET_FILE:jls>
            -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/fixtures/projeto com espaço ação/main.jls")
    set_tests_properties(cli_cmd_unicode_path PROPERTIES PASS_REGULAR_EXPRESSION "unicode-cmd-ok")
endif()
