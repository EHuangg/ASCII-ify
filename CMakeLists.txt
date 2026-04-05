cmake_minimum_required(VERSION 3.24)

project(ASCIIFilter LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    # Make Release builds easy to share without requiring the VC++ redistributable.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_executable(ASCIIFilter WIN32
    src/app.cpp
    src/app.h
    src/ascii_renderer.cpp
    src/ascii_renderer.h
    src/desktop_capture.cpp
    src/desktop_capture.h
    src/glyph_atlas.cpp
    src/glyph_atlas.h
    src/main.cpp
)

target_compile_definitions(ASCIIFilter PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

if(MSVC)
    target_compile_options(ASCIIFilter PRIVATE /W4 /permissive-)
else()
    target_compile_options(ASCIIFilter PRIVATE -Wall -Wextra -Wpedantic)
endif()

target_link_libraries(ASCIIFilter PRIVATE
    d3d11
    d3dcompiler
    dxgi
    gdi32
    user32
)
