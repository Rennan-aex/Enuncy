cmake_minimum_required(VERSION 3.25)
if(DEFINED ENV{VSCMD_ARG_TGT_ARCH} AND NOT "$ENV{VSCMD_ARG_TGT_ARCH}" STREQUAL "x64")
    message(FATAL_ERROR "Enuncy requer MSVC x64. Abra um terminal de desenvolvimento x64.")
endif()

# Evita depender do servidor de PDB durante a compilação e as sondagens do CMake.
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")
project(Enuncy LANGUAGES CXX)

if(NOT WIN32 OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "MSVC"
   OR NOT CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
    message(FATAL_ERROR "Enuncy requer MSVC x64 no Windows. Use o terminal x64 e um novo diretorio de build.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(enuncy_core STATIC src/core.cpp src/settings.cpp src/session.cpp src/shortcuts.cpp)
target_link_libraries(enuncy_core PUBLIC shell32 ole32 advapi32)
target_include_directories(enuncy_core PUBLIC src)
add_executable(enuncy WIN32 src/main.cpp src/host.cpp)
target_link_libraries(enuncy PRIVATE enuncy_core shell32)
add_executable(host_tests tests/host.cpp src/host.cpp)
target_link_libraries(host_tests PRIVATE enuncy_core shell32)
add_executable(enuncy_tests tests/core.cpp)
target_link_libraries(enuncy_tests PRIVATE enuncy_core)

add_executable(settings_tests tests/settings.cpp)
target_link_libraries(settings_tests PRIVATE enuncy_core)

add_executable(session_tests tests/session.cpp)
target_link_libraries(session_tests PRIVATE enuncy_core)

add_executable(shortcut_tests tests/shortcuts.cpp)
target_link_libraries(shortcut_tests PRIVATE enuncy_core)

foreach(target IN ITEMS enuncy_core enuncy enuncy_tests host_tests settings_tests session_tests shortcut_tests)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
endforeach()

enable_testing()
foreach(scenario IN ITEMS flow focus suspend remap conflict)
    add_test(NAME shortcuts_${scenario} COMMAND shortcut_tests ${scenario})
    set_tests_properties(shortcuts_${scenario} PROPERTIES LABELS B6 TIMEOUT 10)
endforeach()
foreach(scenario IN ITEMS flow pause cancel failure focus drafts stale)
    add_test(NAME session_${scenario} COMMAND session_tests ${scenario})
    set_tests_properties(session_${scenario} PROPERTIES LABELS B5 TIMEOUT 10)
endforeach()
foreach(scenario IN ITEMS restart legacy invalid write_failure startup)
    add_test(NAME settings_${scenario} COMMAND settings_tests ${scenario})
    set_tests_properties(settings_${scenario} PROPERTIES LABELS B4 TIMEOUT 10)
endforeach()
add_test(NAME core_lifecycle COMMAND enuncy_tests)
add_test(NAME startup COMMAND enuncy --self-test)
add_test(NAME invalid_argument COMMAND "${CMAKE_COMMAND}"
    "-DPROGRAM=$<TARGET_FILE:enuncy>" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/invalid_argument.cmake")
set_tests_properties(core_lifecycle startup invalid_argument PROPERTIES LABELS B1 TIMEOUT 10)
foreach(scenario IN ITEMS duplicate unavailable recreate registration early_exit)
    add_test(NAME host_${scenario} COMMAND host_tests ${scenario})
    set_tests_properties(host_${scenario} PROPERTIES LABELS B3 TIMEOUT 10)
endforeach()
