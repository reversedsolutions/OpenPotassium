# PotassiumDeps.cmake — targets for every vendored third-party dependency.
#
# Everything is built from the sources in ../third_party (pinned versions in
# THIRD_PARTY.md). No prebuilt .lib from another machine, no tools_runtime
# tree, no absolute paths outside this repository.
#
# All static targets use the /MT CRT (MultiThreaded), matching the original
# Stage-2 binaries, which statically link the CRT.

include_guard(GLOBAL)

get_filename_component(_potassium_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(POTASSIUM_THIRD_PARTY_DIR "${_potassium_root}/third_party"
    CACHE PATH "Vendored third-party sources (all builds come from here)")

function(potassium_static_crt _target)
    if(MSVC AND TARGET ${_target})
        set_target_properties(${_target} PROPERTIES
            MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
endfunction()

macro(potassium_require_dir _dir _what)
    if(NOT IS_DIRECTORY "${_dir}")
        message(FATAL_ERROR
            "${_what} not found in '${_dir}'. "
            "See THIRD_PARTY.md for the pinned source/version to vendor there.")
    endif()
endmacro()

# ---------------------------------------------------------------- Crypto++
# Folder is named "cryptopp" on purpose: sources include <cryptopp/sha.h>,
# so the include root is third_party/ itself. Version 8.9.0 (see THIRD_PARTY.md).
function(potassium_add_cryptopp)
    if(TARGET cryptopp)
        return()
    endif()
    set(_dir "${POTASSIUM_THIRD_PARTY_DIR}/cryptopp")
    potassium_require_dir("${_dir}" "Crypto++ 8.9.0 sources")
    file(GLOB _src "${_dir}/*.cpp")
    # Library sources only: drop benchmarks, validators and test programs.
    list(FILTER _src EXCLUDE REGEX
        "/(bench[0-9]*|validat[0-9]*|regtest[0-9]*|cryptest|dlltest|datatest|fipstest|fipsalgt|test|pch)\\.cpp$")
    # x64 MASM routines (Baseline_Add/Sub, SHA256_*_SSE2, CPUID64/XGETBV64 in
    # x64dll.asm; Rijndael/Salsa20 SSE2 in x64masm.asm) — without these the
    # link fails with 7 unresolved externals (measured 2026-12-09).
    if(MSVC)
        # ASM_MASM is enabled by the consuming project (see src/executor/CMakeLists.txt).
        # Calling enable_language() here would scope the MASM rule to this function.
        list(APPEND _src "${_dir}/x64dll.asm" "${_dir}/x64masm.asm")
    endif()
    add_library(cryptopp STATIC ${_src})
    target_include_directories(cryptopp PUBLIC "${POTASSIUM_THIRD_PARTY_DIR}")
    target_compile_definitions(cryptopp PRIVATE _CRT_SECURE_NO_WARNINGS)
    if(MSVC)
        target_compile_options(cryptopp PRIVATE /W3 /EHsc)
    endif()
    potassium_static_crt(cryptopp)
endfunction()

# ------------------------------------------------------------------- ImGui
# v1.91.6-docking. Core + Win32 + DX11 backends (the original executor's set).
function(potassium_add_imgui)
    if(TARGET imgui)
        return()
    endif()
    set(_dir "${POTASSIUM_THIRD_PARTY_DIR}/imgui-1.91.6-docking")
    potassium_require_dir("${_dir}" "ImGui 1.91.6-docking sources")
    add_library(imgui STATIC
        "${_dir}/imgui.cpp"
        "${_dir}/imgui_draw.cpp"
        "${_dir}/imgui_tables.cpp"
        "${_dir}/imgui_widgets.cpp"
        "${_dir}/imgui_demo.cpp"
        "${_dir}/backends/imgui_impl_win32.cpp"
        "${_dir}/backends/imgui_impl_dx11.cpp")
    target_include_directories(imgui PUBLIC "${_dir}" "${_dir}/backends")
    target_link_libraries(imgui PUBLIC d3d11 dxgi imm32 dwmapi)
    potassium_static_crt(imgui)
endfunction()

# -------------------------------------------------------------------- zstd
# v1.5.7, static-only subset (common/compress/decompress/dictBuilder, no legacy).
function(potassium_add_zstd)
    if(TARGET zstd_static)
        return()
    endif()
    set(_dir "${POTASSIUM_THIRD_PARTY_DIR}/zstd-1.5.7")
    potassium_require_dir("${_dir}/lib" "zstd 1.5.7 sources")
    enable_language(C)
    file(GLOB _src
        "${_dir}/lib/common/*.c"
        "${_dir}/lib/compress/*.c"
        "${_dir}/lib/decompress/*.c"
        "${_dir}/lib/dictBuilder/*.c")
    add_library(zstd_static STATIC ${_src})
    target_include_directories(zstd_static PUBLIC "${_dir}/lib")
    target_compile_definitions(zstd_static PRIVATE ZSTD_STATIC_LINKING_ONLY)
    potassium_static_crt(zstd_static)
endfunction()

# -------------------------------------------------------------- IXWebSocket
# v11.4.6 with TLS via vendored mbedTLS (the executor connects to wss://).
# Set POTASSIUM_IXWEBSOCKET_TLS=OFF to build without TLS (wss:// then fails
# at runtime, ws:// still works).
function(potassium_add_ixwebsocket)
    if(TARGET ixwebsocket)
        return()
    endif()
    set(_dir "${POTASSIUM_THIRD_PARTY_DIR}/ixwebsocket-11.4.6")
    potassium_require_dir("${_dir}" "IXWebSocket 11.4.6 sources")
    option(POTASSIUM_IXWEBSOCKET_TLS "Build IXWebSocket with mbedTLS (wss://)" ON)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    if(POTASSIUM_IXWEBSOCKET_TLS)
        set(_mbed "${POTASSIUM_THIRD_PARTY_DIR}/mbedtls-3.6.2")
        potassium_require_dir("${_mbed}" "mbedTLS 3.6.2 sources (for IXWebSocket TLS)")
        set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
        set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
        set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
        add_subdirectory("${_mbed}" "${CMAKE_BINARY_DIR}/third_party/mbedtls" EXCLUDE_FROM_ALL)
        # mbedTLS defaults to /MD; the executor (and every other vendored
        # library) uses /MT, so align its three targets with the static CRT.
        foreach(_mbed_target mbedtls mbedx509 mbedcrypto)
            if(TARGET ${_mbed_target})
                potassium_static_crt(${_mbed_target})
            endif()
        endforeach()
        # Pre-seed the variables IXWebSocket's CMake checks before find_package.
        # Link by .lib path (not target names): IXWebSocket's install(EXPORT)
        # fails generation if its link dependencies are targets in no export set.
        set(MBEDTLS_FOUND TRUE)
        set(MBEDTLS_INCLUDE_DIRS "${_mbed}/include" CACHE PATH "" FORCE)
        # Use generator expressions instead of a hard-coded /Release/ path:
        # Ninja is single-config (libraries land directly in library/), while
        # Visual Studio is multi-config (Debug/Release subdirectories).
        set(MBEDTLS_LIBRARIES
            "$<TARGET_FILE:mbedtls>;$<TARGET_FILE:mbedx509>;$<TARGET_FILE:mbedcrypto>"
            CACHE STRING "" FORCE)
        set(MBEDTLS_VERSION_GREATER_THAN_3 TRUE)
        set(USE_TLS ON CACHE BOOL "" FORCE)
        set(USE_MBED_TLS ON CACHE BOOL "" FORCE)
        set(USE_OPEN_SSL OFF CACHE BOOL "" FORCE)
    endif()
    # IXWebSocket's CMake does find_package(ZLIB REQUIRED) when USE_ZLIB=ON
    # (measured 2026-12-09: configure failed with "Could NOT find ZLIB").
    # Build the vendored zlib 1.3.1 first and pre-seed FindZLIB's variables.
    set(_zlib "${POTASSIUM_THIRD_PARTY_DIR}/zlib-1.3.1")
    potassium_require_dir("${_zlib}" "zlib 1.3.1 sources (for IXWebSocket)")
    add_subdirectory("${_zlib}" "${CMAKE_BINARY_DIR}/third_party/zlib" EXCLUDE_FROM_ALL)
    potassium_static_crt(zlibstatic)
    # zlib.h (source) includes "zconf.h", which zlib's CMake generates into its
    # binary dir. FindZLIB exposes a single include dir, so stage a combined
    # include dir with both headers (measured: C1083 zconf.h without this).
    set(_zinc "${CMAKE_BINARY_DIR}/third_party/zlib-include")
    file(MAKE_DIRECTORY "${_zinc}")
    file(COPY_FILE "${_zlib}/zlib.h" "${_zinc}/zlib.h" ONLY_IF_DIFFERENT)
    file(COPY_FILE "${CMAKE_BINARY_DIR}/third_party/zlib/zconf.h" "${_zinc}/zconf.h" ONLY_IF_DIFFERENT)
    set(ZLIB_INCLUDE_DIR "${_zinc}" CACHE PATH "" FORCE)
    # FindZLIB consumes plain paths (generator expressions are treated as
    # literal filenames), so branch on the generator type: Ninja is
    # single-config, Visual Studio puts libraries in per-config subdirectories.
    if(CMAKE_CONFIGURATION_TYPES)
        set(_zlib_release "${CMAKE_BINARY_DIR}/third_party/zlib/Release/zlibstatic.lib")
        set(_zlib_debug   "${CMAKE_BINARY_DIR}/third_party/zlib/Debug/zlibstaticd.lib")
    else()
        set(_zlib_release "${CMAKE_BINARY_DIR}/third_party/zlib/zlibstatic.lib")
        set(_zlib_debug   "${CMAKE_BINARY_DIR}/third_party/zlib/zlibstatic.lib")
    endif()
    set(ZLIB_LIBRARY_RELEASE "${_zlib_release}" CACHE FILEPATH "" FORCE)
    set(ZLIB_LIBRARY_DEBUG "${_zlib_debug}" CACHE FILEPATH "" FORCE)
    set(ZLIB_LIBRARY "${_zlib_release}" CACHE FILEPATH "" FORCE)
    add_subdirectory("${_dir}" "${CMAKE_BINARY_DIR}/third_party/ixwebsocket" EXCLUDE_FROM_ALL)
    potassium_static_crt(ixwebsocket)
    # zlibstatic is linked by .lib path (see above), so the dependency is
    # invisible to the MSBuild/Ninja graph; force build order explicitly.
    if(TARGET ixwebsocket AND TARGET zlibstatic)
        add_dependencies(ixwebsocket zlibstatic)
    endif()
    # mbedTLS libs are linked by path (see above): force build order explicitly.
    if(POTASSIUM_IXWEBSOCKET_TLS AND TARGET ixwebsocket AND TARGET mbedtls)
        add_dependencies(ixwebsocket mbedtls mbedx509 mbedcrypto)
        # IXWebSocket only sets this when it runs FindMbedTLS itself; we seeded
        # MBEDTLS_FOUND, so set it here. mbedTLS 3.6.2's pk_parse_keyfile is the
        # 5-arg form this branch selects (measured: C2660 without it).
        target_compile_definitions(ixwebsocket PRIVATE IXWEBSOCKET_USE_MBED_TLS_MIN_VERSION_3)
    endif()
endfunction()

# --------------------------------------------------------------------- Luau
# 0.747, static, /MT (LUAU_STATIC_CRT).
function(potassium_add_luau)
    if(TARGET Luau.VM)
        return()
    endif()
    set(_dir "${POTASSIUM_THIRD_PARTY_DIR}/luau-0.747")
    potassium_require_dir("${_dir}" "Luau 0.747 sources")
    set(LUAU_BUILD_CLI OFF CACHE BOOL "" FORCE)
    set(LUAU_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(LUAU_BUILD_WEB OFF CACHE BOOL "" FORCE)
    set(LUAU_STATIC_CRT ON CACHE BOOL "" FORCE)
    set(LUAU_WERROR OFF CACHE BOOL "" FORCE)
    add_subdirectory("${_dir}" "${CMAKE_BINARY_DIR}/third_party/luau" EXCLUDE_FROM_ALL)
endfunction()

# ----------------------------------------------------------------- mimalloc
# 2.1.7 static. The B2 Rust staticlib references mi_option_set (via
# init_mimalloc_options, (@0x140009700) — this target provides it.
function(potassium_add_mimalloc)
    if(TARGET mimalloc-static)
        return()
    endif()
    set(_dir "${POTASSIUM_THIRD_PARTY_DIR}/mimalloc-2.1.7")
    potassium_require_dir("${_dir}" "mimalloc 2.1.7 sources")
    set(MI_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(MI_BUILD_STATIC ON CACHE BOOL "" FORCE)
    set(MI_BUILD_OBJECT OFF CACHE BOOL "" FORCE)
    set(MI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(MI_OVERRIDE OFF CACHE BOOL "" FORCE)
    add_subdirectory("${_dir}" "${CMAKE_BINARY_DIR}/third_party/mimalloc" EXCLUDE_FROM_ALL)
    potassium_static_crt(mimalloc-static)
endfunction()
