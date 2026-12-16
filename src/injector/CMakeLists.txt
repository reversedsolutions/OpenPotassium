cmake_minimum_required(VERSION 3.20)
project(PotassiumInjector LANGUAGES CXX)

# Crypto++ x64 needs its MASM sources (Baseline_Add/Sub, SHA256_SSE2,
# CPUID64/XGETBV64, Rijndael SSE2). Enable after project() so MSVC is known.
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

# --- Optional proprietary signed Intel driver blob ---------------------------
# The original injector embedded iqvw64e.sys (34,568 B, SHA-256 4429f32d...).
# It is third-party signed binary data and is intentionally not redistributed
# in this open-source tree. Supply your own legally obtained copy at configure
# time to restore the byte-exact embedding:
#   cmake -DPOTASSIUM_IQVW64E_PATH=C:\path\to\iqvw64e.sys ...
# Without it, a 1-byte placeholder and size 0 are generated; the injector
# builds and reports a clean error if the BYOVD path is used.
set(POTASSIUM_IQVW64E_PATH "" CACHE FILEPATH
    "Optional path to a signed iqvw64e.sys to embed (not redistributed)")
set(POTASSIUM_INTEL_BLOB_INC "${CMAKE_CURRENT_BINARY_DIR}/intel_driver_blob.inc")
if(POTASSIUM_IQVW64E_PATH)
    if(NOT EXISTS "${POTASSIUM_IQVW64E_PATH}")
        message(FATAL_ERROR "POTASSIUM_IQVW64E_PATH does not exist: ${POTASSIUM_IQVW64E_PATH}")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${POTASSIUM_IQVW64E_PATH}")
    file(READ "${POTASSIUM_IQVW64E_PATH}" _potassium_intel_hex HEX)
    string(LENGTH "${_potassium_intel_hex}" _potassium_intel_hex_len)
    math(EXPR _potassium_intel_size "${_potassium_intel_hex_len} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _potassium_intel_bytes "${_potassium_intel_hex}")
    file(WRITE "${POTASSIUM_INTEL_BLOB_INC}"
        "// Generated from POTASSIUM_IQVW64E_PATH (${_potassium_intel_size} bytes). Not part of the source tree.\n"
        "alignas(16) const uint8_t g_EmbeddedIntelDriver[${_potassium_intel_size}] = {\n${_potassium_intel_bytes}\n};\n"
        "const std::size_t g_EmbeddedIntelDriverSize = ${_potassium_intel_size};\n")
else()
    file(WRITE "${POTASSIUM_INTEL_BLOB_INC}"
        "// Placeholder: POTASSIUM_IQVW64E_PATH was not supplied at configure time.\n"
        "alignas(16) const uint8_t g_EmbeddedIntelDriver[1] = {0};\n"
        "const std::size_t g_EmbeddedIntelDriverSize = 0;\n")
endif()

# Crypto++ 8.9.0 is built from third_party/cryptopp sources.
# No prebuilt cryptlib.lib, no path outside this repository.
include("${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/PotassiumDeps.cmake")
potassium_add_cryptopp()

add_executable(PotassiumInjector
    src/main.cpp
    src/channel_check.cpp
    src/driver_client.cpp
    src/embedded_drivers.cpp
    src/helpers.cpp
    src/helpers_catalog.cpp
    src/kdmapper.cpp
    src/manual_mapper.cpp
    src/pe_loader_stub.cpp
    src/unused/injector_unused_catalog.cpp
)

target_include_directories(PotassiumInjector PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_BINARY_DIR}"
)

target_compile_definitions(PotassiumInjector PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    target_compile_options(PotassiumInjector PRIVATE /O2 /EHsc /W3)
endif()

set_target_properties(PotassiumInjector PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

target_link_libraries(PotassiumInjector PRIVATE
    cryptopp
    ntdll
    psapi
    advapi32
    user32
)
