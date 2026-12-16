cmake_minimum_required(VERSION 3.20)
project(PotassiumDecompiler LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Both inputs are built from source in this repo:
#   - luau_lifter.lib  <- cargo build --release -p luau-lifter (run by CMake)
#   - mimalloc-static   <- third_party/mimalloc-2.1.7 (provides mi_option_set,
#                          referenced by init_mimalloc_options in the Rust lib)
# Configure from a vcvars64 shell so cargo finds link.exe, e.g.:
#   cmake -G Ninja -S src/decompiler -B build/decompiler && cmake --build build/decompiler
include("${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/PotassiumDeps.cmake")
potassium_add_mimalloc()

set(VENDOR_DIR "${POTASSIUM_THIRD_PARTY_DIR}")

find_program(CARGO_EXECUTABLE
    NAMES cargo
    HINTS "$ENV{USERPROFILE}/.cargo/bin" "$ENV{CARGO_HOME}/bin")

if(NOT CARGO_EXECUTABLE)
    message(FATAL_ERROR
        "cargo not found. Install Rust (https://rustup.rs) and reconfigure. "
        "Searched PATH and %USERPROFILE%\\.cargo\\bin.")
endif()

set(LUAU_LIFTER_LIB "${CMAKE_CURRENT_SOURCE_DIR}/target/release/luau_lifter.lib")

add_custom_command(
    OUTPUT "${LUAU_LIFTER_LIB}"
    COMMAND "${CARGO_EXECUTABLE}" build --release -p luau-lifter
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/crates/luau-lifter/src/lib.rs"
    COMMENT "Building luau-lifter staticlib with cargo"
    VERBATIM)
add_custom_target(luau_lifter DEPENDS "${LUAU_LIFTER_LIB}")

add_executable(Decompiler cpp/main.cpp)
add_dependencies(Decompiler luau_lifter)

target_include_directories(Decompiler PRIVATE
    "${VENDOR_DIR}/cpp-httplib"
)

target_compile_definitions(Decompiler PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    target_compile_options(Decompiler PRIVATE /O2 /EHsc /W3)
endif()

set_target_properties(Decompiler PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

target_link_libraries(Decompiler PRIVATE
    "${LUAU_LIFTER_LIB}"
    mimalloc-static
    ws2_32
    bcrypt
    userenv
    ntdll
    advapi32
    crypt32
    psapi
    synchronization
)
