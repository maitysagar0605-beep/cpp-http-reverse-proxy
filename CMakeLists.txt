cmake_minimum_required(VERSION 3.16)
project(cpp_http_reverse_proxy VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Release optimizations and warnings
if(MSVC)
    add_compile_options(/O2 /W4)
else()
    add_compile_options(-O3 -Wall -Wextra -Wpedantic)
endif()

find_package(Threads REQUIRED)

add_executable(reverse_proxy
    src/main.cpp
    src/http_parser.cpp
    src/connection_pool.cpp
    src/load_balancer.cpp
    src/health_checker.cpp
)

target_include_directories(reverse_proxy PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(reverse_proxy PRIVATE Threads::Threads)

# Link Winsock2 automatically on Windows
if(WIN32)
    target_link_libraries(reverse_proxy PRIVATE ws2_32)
endif()