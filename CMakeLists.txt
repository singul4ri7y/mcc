cmake_minimum_required(VERSION 4.3)
project(MCC VERSION 0.1.0 LANGUAGES C)

# Set C standard
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

# Build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()
string(TOLOWER "${CMAKE_BUILD_TYPE}" build_type)

if(build_type STREQUAL "debug")
    message(STATUS "Configuring Debug mode")
elseif(build_type STREQUAL "release")
    message(STATUS "Configuring Release mode")
else()
    message(FATAL_ERROR "CMAKE_BUILD_TYPE unrecognized - ${build_type}, available: Debug, Release")
endif()

# Compiler warnings and other flags
if(MSVC)
    # Haswell uArch for MSVC
    if(NOT ARCH)
        set(ARCH AVX2 CACHE STRING "Microarchitecture type for MSVC")
    endif()
    
    add_compile_options(/W4 /WX /favor:AMD64 /arch:${ARCH})
else()
    add_compile_options(-pedantic -mavx2 -Wall -Wextra 
        -Wformat-security -Wundef -Wuninitialized -Wunused)
endif()

# Detect platform type
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(PLATFORM linux)
    message(STATUS "Using MCC platform: linux")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(PLATFORM windows)
    message(STATUS "Using MCC platform: win")
else()
    message(FATAL_ERROR "Unsupported platform: ${CMAKE_SYSTEM_NAME}")
endif()

## ADD PLATFORM SPECIFIC CODE IF NEED BE.

# Source files (recursive)
file(GLOB_RECURSE SOURCE_FILES CONFIGURE_DEPENDS "src/*.c")

# Compiler executable
add_executable(mcc ${SOURCE_FILES})

# Includes
target_include_directories(mcc PRIVATE "include/")

# Build type specific flags
if(build_type STREQUAL "debug")
    target_compile_definitions(mcc PRIVATE MCC_BUILD_DEBUG)

    if(MSVC)
        target_compile_options(mcc PRIVATE /Od /Zi /RTC1 /MDd)
    else()
        target_compile_options(mcc PRIVATE -g -O0)
    endif()
else()
    target_compile_definitions(mcc PRIVATE MCC_BUILD_RELEASE)

    if(MSVC)
        target_compile_options(mcc PRIVATE /O2 /Oi /GL /MD)
    else()
        target_compile_options(mcc PRIVATE -O3)
    endif()
endif()

# Set compile time macros
target_compile_definitions(mcc PRIVATE
    PROJECT_VERSION="${PROJECT_VERSION}"
)