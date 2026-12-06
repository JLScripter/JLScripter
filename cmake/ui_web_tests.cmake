# UI V3 tests are separate from Win32 capability regressions.
if(NOT JLS_BUILD_TESTS)
  return()
endif()
get_property(JLS_LEGACY_UI_TESTS DIRECTORY PROPERTY TESTS)
# The shared attribute validator now verifies native StyleObject values. Parser
# test executables also link ui_schema.cpp, so they need its existing runtime
# type implementation, just as the product and UI unit tests already do.
foreach(target IN ITEMS jls_exception_parser_unit jls_return_alias_parser_unit)
  if(TARGET ${target})
    target_sources(${target} PRIVATE src/std/style/style_object.cpp)
  endif()
endforeach()
foreach(test IN LISTS JLS_LEGACY_UI_TESTS)
  if(test MATCHES "ui_|style|preview")
    set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT "JLS_UI_RENDERER=win32")
  endif()
endforeach()

add_library(jls_ui_web_test_support STATIC ${JLS_UI_TEST_SOURCES}
  src/std/style/style_web.cpp src/std/ui/ui_document.cpp src/std/ui/ui_web_document.cpp
  src/std/ui/ui_bitmap.cpp src/std/ui/ui_defaults.cpp src/std/ui/ui_layout.cpp
  src/std/ui/ui_viewport.cpp src/std/ui/ui_device.cpp src/std/ui/ui_preview_layout.cpp
  src/runtime/files/file_service.cpp src/runtime/files/file_platform.cpp
  src/runtime/security/permission_broker.cpp src/runtime/text/string_core.cpp
  src/runtime/collections/collection_methods.cpp src/runtime/collections/list_methods.cpp
  src/runtime/collections/object_methods.cpp src/runtime/text/string_methods.cpp
  src/runtime/text/string_operations.cpp
  src/runtime/time/civil_time.cpp src/runtime/time/time_runtime.cpp
  src/std/json/json_parser.cpp src/std/json/json_format.cpp)
target_include_directories(jls_ui_web_test_support PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_include_directories(jls_ui_web_test_support SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb")
target_link_libraries(jls_ui_web_test_support PUBLIC OpenSSL::Crypto Threads::Threads)
if(WIN32)
  target_link_libraries(jls_ui_web_test_support PUBLIC user32 gdi32 shell32 advapi32)
endif()
add_executable(jls_ui_web_document_unit tests/unit/ui_web_document_test.cpp)
target_link_libraries(jls_ui_web_document_unit PRIVATE jls_ui_web_test_support)
add_test(NAME ui_web_document_unit COMMAND jls_ui_web_document_unit)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/unit/ui_web_style_test.cpp")
  add_executable(jls_ui_web_style_unit tests/unit/ui_web_style_test.cpp)
  target_link_libraries(jls_ui_web_style_unit PRIVATE jls_ui_web_test_support)
  add_test(NAME ui_web_style_unit COMMAND jls_ui_web_style_unit)
endif()
add_test(NAME ui_web_window_model COMMAND $<TARGET_FILE:jls> --no-color run
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_v3_window_model.jls")
set_tests_properties(ui_web_window_model PROPERTIES PASS_REGULAR_EXPRESSION "UI_V3_WINDOW_MODEL_OK" TIMEOUT 30)
if(WIN32 AND JLS_ENABLE_WEBVIEW2 AND COMMAND jls_enable_webview2)
  add_executable(jls_ui_webview_integration tests/unit/ui_webview_integration.cpp
    src/std/ui/ui_webview_win32.cpp src/std/ui/ui_preview_win32.cpp src/std/ui/ui_preview_panel_win32.cpp)
  target_link_libraries(jls_ui_webview_integration PRIVATE jls_ui_web_test_support
    user32 gdi32 shell32 ole32 uuid comctl32 dwmapi)
  jls_enable_webview2(jls_ui_webview_integration)
  add_test(NAME ui_webview_real COMMAND jls_ui_webview_integration
    "${CMAKE_CURRENT_SOURCE_DIR}/artifacts/ui-style-v3/webview-reference.png")
  # These tests share desktop focus and the WebView accessibility tree.
  set_tests_properties(ui_webview_real PROPERTIES TIMEOUT 45 RUN_SERIAL TRUE)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_ui_web_events.ps1")
    add_test(NAME ui_preview_studio_web_real COMMAND powershell.exe -NoProfile -File
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_ui_web_events.ps1" -Jls $<TARGET_FILE:jls>
      -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_v3_events.jls" -PreviewStudio)
    set_tests_properties(ui_preview_studio_web_real PROPERTIES TIMEOUT 55 RUN_SERIAL TRUE ENVIRONMENT "JLS_UI_RENDERER=web")
    add_test(NAME ui_web_events_jls_real COMMAND powershell.exe -NoProfile -File
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_ui_web_events.ps1" -Jls $<TARGET_FILE:jls>
      -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_v3_events.jls"
      -EvidenceDirectory "${CMAKE_CURRENT_SOURCE_DIR}/artifacts/ui-style-v3")
    set_tests_properties(ui_web_events_jls_real PROPERTIES TIMEOUT 45 RUN_SERIAL TRUE ENVIRONMENT "JLS_UI_RENDERER=web")
    add_test(NAME ui_web_cancel_callback_real COMMAND powershell.exe -NoProfile -File
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_ui_web_events.ps1" -Jls $<TARGET_FILE:jls>
      -Fixture "${CMAKE_CURRENT_SOURCE_DIR}/tests/modules/ui/ui_v3_events.jls" -CancelCallback)
    set_tests_properties(ui_web_cancel_callback_real PROPERTIES TIMEOUT 45 RUN_SERIAL TRUE ENVIRONMENT "JLS_UI_RENDERER=web")
    add_test(NAME ui_web_examples_real COMMAND powershell.exe -NoProfile -File
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_ui_web_events.ps1" -Jls $<TARGET_FILE:jls>
      -ExamplesDirectory "${CMAKE_CURRENT_SOURCE_DIR}/examples/ui-v3"
      -EvidenceDirectory "${CMAKE_CURRENT_SOURCE_DIR}/artifacts/ui-style-v3")
    set_tests_properties(ui_web_examples_real PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE ENVIRONMENT "JLS_UI_RENDERER=web")
  endif()
endif()
