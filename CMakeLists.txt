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

find_package(OpenSSL REQUIRED)

add_library(hash_util src/hash_util.cpp)
target_include_directories(hash_util PUBLIC include)
target_link_libraries(hash_util PUBLIC OpenSSL::Crypto)

add_library(cache src/cache.cpp)
target_link_libraries(cache PUBLIC redis_client hash_util)

add_library(auth src/auth.cpp)
target_link_libraries(auth PUBLIC redis_client hash_util)

add_executable(auth_demo tools/auth_demo.cpp)
target_link_libraries(auth_demo auth)

add_executable(cache_demo tools/cache_demo.cpp)
target_link_libraries(cache_demo cache)

add_executable(hashpw tools/hashpw.cpp)
target_link_libraries(hashpw hash_util)

add_executable(login_demo tools/login_demo.cpp)
target_link_libraries(login_demo auth)