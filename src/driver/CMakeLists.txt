cmake_minimum_required(VERSION 3.20)
project(PotassiumDriver LANGUAGES C)

if(NOT WIN32)
    message(FATAL_ERROR "Potassium kernel driver targets Windows x64 (WDK).")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_C_FLAGS_DEBUG "")
set(CMAKE_C_FLAGS_RELEASE "")
set(CMAKE_C_FLAGS "")
set(CMAKE_C_STANDARD_LIBRARIES "" CACHE STRING "" FORCE)
set(CMAKE_EXE_LINKER_FLAGS "" CACHE STRING "" FORCE)
set(CMAKE_EXE_LINKER_FLAGS_RELEASE "" CACHE STRING "" FORCE)

# Locate Windows Driver Kit (WDK) 10 headers and libraries
set(WDK_ROOT "C:/Program Files (x86)/Windows Kits/10" CACHE PATH "Windows Kits 10 root")
file(GLOB _wdk_versions LIST_DIRECTORIES true "${WDK_ROOT}/Include/10.*")
list(SORT _wdk_versions ORDER DESCENDING)
if(NOT _wdk_versions)
    message(FATAL_ERROR "WDK not found under '${WDK_ROOT}'. Install the Windows Driver Kit (SDK+WDK 10.0.26100.0, component 'Windows Driver Kit').")
endif()
list(GET _wdk_versions 0 _latest_wdk_inc)
get_filename_component(WDK_VERSION "${_latest_wdk_inc}" NAME)

set(WDK_KM_INC "${WDK_ROOT}/Include/${WDK_VERSION}/km")
set(WDK_SHARED_INC "${WDK_ROOT}/Include/${WDK_VERSION}/shared")
set(WDK_KM_CRT_INC "${WDK_ROOT}/Include/${WDK_VERSION}/km/crt")
set(WDK_KM_LIB "${WDK_ROOT}/Lib/${WDK_VERSION}/km/x64")

# Fail fast with an actionable message (SDK-only installs have um/ headers but no km/).
if(NOT EXISTS "${WDK_KM_INC}/ntddk.h" OR NOT EXISTS "${WDK_KM_LIB}/ntoskrnl.lib")
    # Fallback: official WDK NuGet package (Microsoft.Windows.WDK.x64 10.0.26100),
    # extracted locally; the SDK is Microsoft-proprietary, so it is a local build
    # cache (build/wdk-nuget, gitignored), never vendored into this repo.
    # Point -DPOTASSIUM_WDK_NUGET_DIR=<extracted nupkg> or set WDK_NUGET_DIR.
    set(POTASSIUM_WDK_NUGET_DIR "" CACHE PATH "Extracted Microsoft.Windows.WDK.x64 NuGet package")
    if(NOT POTASSIUM_WDK_NUGET_DIR AND DEFINED ENV{WDK_NUGET_DIR})
        set(POTASSIUM_WDK_NUGET_DIR "$ENV{WDK_NUGET_DIR}")
    endif()
    if(NOT POTASSIUM_WDK_NUGET_DIR)
        set(POTASSIUM_WDK_NUGET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../build/wdk-nuget")
    endif()
    file(GLOB_RECURSE _nuget_ntddk LIST_DIRECTORIES false "${POTASSIUM_WDK_NUGET_DIR}/ntddk.h")
    file(GLOB_RECURSE _nuget_ntos LIST_DIRECTORIES false "${POTASSIUM_WDK_NUGET_DIR}/ntoskrnl.lib")
    if(_nuget_ntddk AND _nuget_ntos)
        list(GET _nuget_ntddk 0 _ntddk_h)
        list(GET _nuget_ntos 0 _ntos_lib)
        get_filename_component(WDK_KM_INC "${_ntddk_h}" DIRECTORY)
        get_filename_component(WDK_KM_LIB "${_ntos_lib}" DIRECTORY)
        # shared/ucrt headers come from the installed Windows SDK.
        set(WDK_SHARED_INC "${WDK_ROOT}/Include/${WDK_VERSION}/shared")
        set(WDK_KM_CRT_INC "${WDK_KM_INC}/crt")
        message(STATUS "WDK via NuGet: ${POTASSIUM_WDK_NUGET_DIR} (km=${WDK_KM_INC})")
    else()
        message(FATAL_ERROR
            "WDK kernel headers/libs missing for ${WDK_VERSION} (expected '${WDK_KM_INC}/ntddk.h' and '${WDK_KM_LIB}/ntoskrnl.lib'). "
            "This host has only the Windows SDK. Install the matching WDK ${WDK_VERSION} OR extract the official NuGet package "
            "Microsoft.Windows.WDK.x64 10.0.26100.6584 into build/wdk-nuget (see README) and reconfigure.")
    endif()
endif()

add_executable(potassium_driver
    src/driver_main.c
    src/ioctl_dispatch.c
    src/memory_ops.c
    src/page_tables.c
    src/thread_ops.c
)

set_target_properties(potassium_driver PROPERTIES
    SUFFIX ".sys"
    RUNTIME_OUTPUT_NAME "potassium_driver"
)

target_include_directories(potassium_driver PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${WDK_KM_INC}"
    "${WDK_SHARED_INC}"
    "${WDK_KM_CRT_INC}"
)

target_compile_definitions(potassium_driver PRIVATE
    _AMD64_
    AMD64
    _WIN64
    NDEBUG
)

target_compile_options(potassium_driver PRIVATE
    /kernel
    /GS-
    /W3
    /O2
    /Oi
)

target_link_options(potassium_driver PRIVATE
    /DRIVER
    /SUBSYSTEM:NATIVE
    /ENTRY:DriverEntry
    /NODEFAULTLIB
    /MANIFEST:NO
    /INTEGRITYCHECK
    /MERGE:_TEXT=.text
    /OPT:REF
    /OPT:ICF
)

target_link_libraries(potassium_driver PRIVATE
    "${WDK_KM_LIB}/ntoskrnl.lib"
    "${WDK_KM_LIB}/hal.lib"
    "${WDK_KM_LIB}/BufferOverflowK.lib"
)
