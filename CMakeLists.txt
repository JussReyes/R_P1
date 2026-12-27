cmake_minimum_required(VERSION 3.16)
project(project1 CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(HIREDIS REQUIRED hiredis)

add_library(redis_client src/redis_client.cpp)
target_include_directories(redis_client PUBLIC include ${HIREDIS_INCLUDE_DIRS})
target_link_libraries(redis_client PUBLIC ${HIREDIS_LIBRARIES})

add_executable(demo tools/demo.cpp)
target_link_libraries(demo redis_client)