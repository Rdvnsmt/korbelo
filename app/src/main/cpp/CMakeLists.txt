cmake_minimum_required(VERSION 3.22.1)
project(korbelo_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(KORBELO_HOST_TESTS "Build desktop unit tests" OFF)

set(CORE_SOURCES
    Mesh.cpp
    Scene.cpp
    Camera.cpp
    Exporter.cpp
    Importer.cpp
    ProjectIO.cpp
)

if (KORBELO_HOST_TESTS)
    add_executable(korbelo_tests
        ${CORE_SOURCES}
        tests/test_core.cpp
    )
    target_include_directories(korbelo_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    if (MSVC)
        target_compile_options(korbelo_tests PRIVATE /W3 /permissive- /utf-8)
    else()
        target_compile_options(korbelo_tests PRIVATE -Wall -Wextra)
    endif()
else()
    add_library(korbelo_engine SHARED
        ${CORE_SOURCES}
        Renderer.cpp
        Engine.cpp
        jni_bridge.cpp
    )
    target_include_directories(korbelo_engine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(korbelo_engine
        GLESv3
        EGL
        android
        log
    )
endif()
