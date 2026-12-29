cmake_minimum_required(VERSION 3.16)
project(reverse-proxy CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_options(-Wall -Wextra -Wpedantic)

add_executable(reverse-proxy
    src/main.cpp
    src/http.cpp
    src/proxy.cpp
    src/thread_pool.cpp
)

target_include_directories(reverse-proxy PRIVATE include)
target_link_libraries(reverse-proxy PRIVATE pthread)