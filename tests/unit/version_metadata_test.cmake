# Regression test for the active release metadata. Historical releases,
# third-party dependencies and archived artifacts deliberately stay out of scope.
# Usage:
# cmake -DSOURCE_DIRECTORY=... -DBUILD_DIRECTORY=... -DJLS_EXECUTABLE=... -P ...
cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED SOURCE_DIRECTORY OR SOURCE_DIRECTORY STREQUAL "")
    get_filename_component(SOURCE_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
endif()

function(jls_require_file path)
    if(NOT EXISTS "${path}" OR IS_DIRECTORY "${path}")
        message(FATAL_ERROR "Release version check: required file is missing: ${path}")
    endif()
endfunction()

function(jls_json_get output json)
    string(JSON value ERROR_VARIABLE error GET "${json}" ${ARGN})
    if(NOT error STREQUAL "NOTFOUND")
        message(FATAL_ERROR "Release version check: invalid JSON field ${ARGN}: ${error}")
    endif()
    set(${output} "${value}" PARENT_SCOPE)
endfunction()

function(jls_assert_equal actual expected label)
    if(NOT "${actual}" STREQUAL "${expected}")
        message(FATAL_ERROR
            "Release version check: ${label} differs. Expected '${expected}', got '${actual}'.")
    endif()
endfunction()

function(jls_require_text path expected label)
    jls_require_file("${path}")
    file(READ "${path}" contents)
    string(FIND "${contents}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR
            "Release version check: ${label} is missing '${expected}' in ${path}.")
    endif()
endfunction()

set(metadata_path "${SOURCE_DIRECTORY}/installer/version.json")
jls_require_file("${metadata_path}")
file(READ "${metadata_path}" metadata)
jls_json_get(version "${metadata}" version)
jls_json_get(build "${metadata}" build)
jls_json_get(release_tag "${metadata}" releaseTag)

string(JSON version_type TYPE "${metadata}" version)
string(JSON build_type TYPE "${metadata}" build)
jls_assert_equal("${version_type}" "STRING" "version JSON type")
jls_assert_equal("${build_type}" "NUMBER" "build JSON type")
if(NOT version MATCHES "^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$")
    message(FATAL_ERROR "Release version check: stable version must be MAJOR.MINOR.PATCH: ${version}")
endif()
set(version_csv "${CMAKE_MATCH_1},${CMAKE_MATCH_2},${CMAKE_MATCH_3}")
if(NOT build MATCHES "^(0|[1-9][0-9]*)$" OR build GREATER 65535)
    message(FATAL_ERROR "Release version check: build must be an integer in 0..65535: ${build}")
endif()
jls_assert_equal("${release_tag}" "v${version}" "releaseTag")

set(readme_path "${SOURCE_DIRECTORY}/README.md")
jls_require_file("${readme_path}")
file(STRINGS "${readme_path}" readme_title LIMIT_COUNT 1 ENCODING UTF-8)
jls_assert_equal("${readme_title}" "# JLScript v${version}" "active README title")

set(release_path "${SOURCE_DIRECTORY}/installer/release-assets.json")
jls_require_file("${release_path}")
file(READ "${release_path}" release_json)
foreach(field IN ITEMS version build releaseTag)
    jls_json_get(active_value "${metadata}" ${field})
    jls_json_get(released_value "${release_json}" ${field})
    jls_assert_equal("${released_value}" "${active_value}" "release manifest ${field}")
endforeach()

set(extension_root "${SOURCE_DIRECTORY}/vscode-extension")
jls_require_text("${SOURCE_DIRECTORY}/JLS_AI/__init__.py"
    "__version__ = \"${version}\"" "bundled JLS AI release version")
foreach(package_file IN ITEMS package.json package-lock.json)
    set(package_path "${extension_root}/${package_file}")
    jls_require_file("${package_path}")
    file(READ "${package_path}" package_json)
    jls_json_get(package_version "${package_json}" version)
    jls_assert_equal("${package_version}" "${version}" "extension ${package_file} version")
    if(package_file STREQUAL "package-lock.json")
        # Keep the empty package-root key as an explicit argument: expanding
        # ARGN as a CMake list would discard it and read the wrong JSON path.
        string(JSON lock_root_version ERROR_VARIABLE lock_error
            GET "${package_json}" packages "" version)
        if(NOT lock_error STREQUAL "NOTFOUND")
            message(FATAL_ERROR "Release version check: invalid lock packages[''] version: ${lock_error}")
        endif()
        jls_assert_equal("${lock_root_version}" "${version}" "extension lock packages[''] version")
    endif()
endforeach()

if(DEFINED BUILD_DIRECTORY AND NOT BUILD_DIRECTORY STREQUAL "")
    set(version_header "${BUILD_DIRECTORY}/generated/jls_version.hpp")
    jls_require_text("${version_header}" "#define JLS_VERSION \"${version}\"" "generated runtime version")
    jls_require_text("${version_header}" "#define JLS_BUILD \"${build}\"" "generated runtime build")

    # The PE resource only exists for Windows builds. On other platforms the
    # generated header and executable checks are still mandatory.
    set(pe_resource "${BUILD_DIRECTORY}/generated/jls-version.rc")
    if(WIN32 OR EXISTS "${pe_resource}")
        jls_require_text("${pe_resource}" "FILEVERSION ${version_csv},${build}" "generated PE file version")
        jls_require_text("${pe_resource}" "PRODUCTVERSION ${version_csv},${build}" "generated PE product version")
        jls_require_text("${pe_resource}" "\"ProductVersion\", \"${version}\\0\"" "generated PE version text")
    endif()

    set(inno_include "${SOURCE_DIRECTORY}/installer/generated-version.iss")
    jls_require_text("${inno_include}" "#define AppVersion \"${version}\"" "generated Inno version")
    jls_require_text("${inno_include}" "#define AppBuild \"${build}\"" "generated Inno build")
    jls_require_text("${inno_include}"
        "#define SetupAssetName \"JLScript-${version}-windows-x64-setup.exe\""
        "generated Inno asset name")
endif()

if(NOT DEFINED JLS_EXECUTABLE OR JLS_EXECUTABLE STREQUAL "")
    message(FATAL_ERROR "Release version check: pass -DJLS_EXECUTABLE=<built runtime>.")
endif()
jls_require_file("${JLS_EXECUTABLE}")
execute_process(
    COMMAND "${JLS_EXECUTABLE}" --version
    RESULT_VARIABLE runtime_result
    OUTPUT_VARIABLE runtime_output
    ERROR_VARIABLE runtime_error
    TIMEOUT 15
)
jls_assert_equal("${runtime_result}" "0" "jls --version exit code")
string(STRIP "${runtime_output}" runtime_output)
jls_assert_equal("${runtime_output}" "JLScript ${version}" "built runtime version")
string(STRIP "${runtime_error}" runtime_error)
jls_assert_equal("${runtime_error}" "" "jls --version stderr")

message(STATUS "Release version metadata is consistent: JLScript ${version}, build ${build}.")
