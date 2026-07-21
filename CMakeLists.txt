cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE OR CMAKE_TOOLCHAIN_FILE STREQUAL "")
    message(FATAL_ERROR
        "CMAKE_TOOLCHAIN_FILE is not set.\n"
        "Please specify the OpenHarmony toolchain file, for example:\n"
        "  cmake -S . -B build "
        "-DCMAKE_TOOLCHAIN_FILE=/path/to/native/build/cmake/ohos.toolchain.cmake"
    )
endif()

if(NOT EXISTS "${CMAKE_TOOLCHAIN_FILE}")
    message(FATAL_ERROR
        "The specified CMAKE_TOOLCHAIN_FILE does not exist:\n"
        "  ${CMAKE_TOOLCHAIN_FILE}"
    )
endif()

project(photo-server-native C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_executable(server src/server.c)

target_compile_options(server PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)
