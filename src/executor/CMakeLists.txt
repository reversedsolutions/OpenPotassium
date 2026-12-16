cmake_minimum_required(VERSION 3.20)
project(PotassiumExecutor LANGUAGES CXX C)
# Crypto++ needs its MASM sources on x64. Enable the language at directory
# scope, after project() has detected MSVC (testing MSVC before project()
# is always false on a fresh cache and silently drops the .asm sources).
if(MSVC)
    enable_language(ASM_MASM)
    if(NOT CMAKE_ASM_MASM_COMPILE_OBJECT)
        set(CMAKE_ASM_MASM_COMPILE_OBJECT
            "<CMAKE_ASM_MASM_COMPILER> <DEFINES> <INCLUDES> <FLAGS> -c -Fo <OBJECT> <SOURCE>"
            CACHE INTERNAL "MASM compile rule (VS-bundled CMake workaround)")
    endif()
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Every dependency is built from third_party/ sources (pinned versions there):
# Crypto++ 8.9.0, Luau 0.747, ImGui 1.91.6-docking, IXWebSocket 11.4.6 (+mbedTLS
# 3.6.2 for wss://), zstd 1.5.7. No tools_runtime, no prebuilt /MT .lib files.
include("${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/PotassiumDeps.cmake")
potassium_add_cryptopp()
potassium_add_imgui()
potassium_add_zstd()
potassium_add_ixwebsocket()
potassium_add_luau()

set(VENDOR_DIR "${POTASSIUM_THIRD_PARTY_DIR}")

# --- Generate Lua payload .inc files from the .lua sources (open-source
# --- reproducible: the .lua files are the source of truth, never hand-edited .inc)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(GEN_LUA_DIR "${CMAKE_CURRENT_BINARY_DIR}/gen")
file(MAKE_DIRECTORY "${GEN_LUA_DIR}")
add_custom_command(
    OUTPUT "${GEN_LUA_DIR}/saveinstance_lua.inc"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/gen_lua_inc.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/lua/saveinstance.lua"
            "${GEN_LUA_DIR}/saveinstance_lua.inc" POTSI 16000
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/lua/saveinstance.lua"
            "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/gen_lua_inc.py"
    COMMENT "Generating saveinstance_lua.inc")
add_custom_command(
    OUTPUT "${GEN_LUA_DIR}/copypath_lua.inc"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/gen_lua_inc.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/lua/copypath.lua"
            "${GEN_LUA_DIR}/copypath_lua.inc" POTCP 16000
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/lua/copypath.lua"
            "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/gen_lua_inc.py"
    COMMENT "Generating copypath_lua.inc")
add_custom_target(gen_lua_payloads DEPENDS
    "${GEN_LUA_DIR}/saveinstance_lua.inc" "${GEN_LUA_DIR}/copypath_lua.inc")

file(GLOB EXECUTOR_API_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/environment/apis/*.cpp"
)

add_library(PotassiumExecutor SHARED
    "${GEN_LUA_DIR}/saveinstance_lua.inc"
    "${GEN_LUA_DIR}/copypath_lua.inc"
    src/dllmain.cpp
    src/core_helpers.cpp
    src/core_helpers_catalog.cpp
    src/auth/auth_client.cpp
    src/auth/request_signing.cpp
    src/bypass/code_caves.cpp
    src/environment/registry.cpp
    src/environment/purchase_gate.cpp
    src/environment/platform_helpers.cpp
    src/environment/luau_apis_tables.cpp
    src/environment/luau_apis.cpp
    src/environment/luau_runtime_bridge.cpp
    ${EXECUTOR_API_SOURCES}
    src/ipc/ui_websocket.cpp
    src/net/raknet_send_backlog.cpp
    src/overlay/dx11_imgui.cpp
    src/overlay/drawing_bridge.cpp
    src/overlay/imgui_ime_patch.cpp
    src/overlay/raw_input_sink.cpp
    ${VENDOR_DIR}/imgui-colortextedit/TextEditor.cpp
    src/roblox/class_icons.cpp
    src/roblox/class_tables.cpp
    src/scheduler/task_scheduler.cpp
    src/unused/executor_unused_catalog.cpp
)

set_target_properties(PotassiumExecutor PROPERTIES
    OUTPUT_NAME "Potassium"
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)

target_include_directories(PotassiumExecutor PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${GEN_LUA_DIR}"
    "${VENDOR_DIR}"
    "${VENDOR_DIR}/luau-0.747/Common/include"
    "${VENDOR_DIR}/luau-0.747/Ast/include"
    "${VENDOR_DIR}/luau-0.747/Bytecode/include"
    "${VENDOR_DIR}/luau-0.747/Compiler/include"
    "${VENDOR_DIR}/luau-0.747/VM/include"
    "${VENDOR_DIR}/luau-0.747/VM/src"
)

target_compile_definitions(PotassiumExecutor PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    target_compile_options(PotassiumExecutor PRIVATE /O2 /EHsc /W3 /MP /bigobj)
endif()

target_link_libraries(PotassiumExecutor PRIVATE
    cryptopp
    imgui
    zstd_static
    ixwebsocket
    Luau.VM
    Luau.Compiler
    Luau.Bytecode
    Luau.Ast
    Luau.Common
    d3d11
    dxgi
    d3dcompiler
    windowscodecs
    ws2_32
    wsock32
    shlwapi
    winhttp
    imm32
    bcrypt
    crypt32
    advapi32
    user32
    psapi
    ntdll
)
