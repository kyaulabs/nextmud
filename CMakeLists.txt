cmake_minimum_required(VERSION 3.20)
project(NextMUD LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(ZLIB REQUIRED)
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
add_library(nextmud_import STATIC
    src/installshield.cpp src/dcl.cpp src/zip.cpp src/sources.cpp src/btrieve.cpp src/world.cpp
    src/pack.cpp src/pack_file.cpp)
target_link_libraries(nextmud_import PRIVATE ZLIB::ZLIB OpenSSL::Crypto)
target_include_directories(nextmud_import PUBLIC src)

add_library(nextmud_explore STATIC src/character.cpp src/inventory.cpp src/explore.cpp src/console.cpp)
target_link_libraries(nextmud_explore PUBLIC nextmud_import)

add_executable(nextmud src/main.cpp)
target_link_libraries(nextmud PRIVATE nextmud_explore)

include(CTest)
if(BUILD_TESTING)
    add_executable(archive_tests tests/installshield.cpp)
    target_link_libraries(archive_tests PRIVATE nextmud_import)
    add_test(NAME installshield COMMAND archive_tests)

    add_executable(dcl_tests tests/dcl.cpp)
    target_link_libraries(dcl_tests PRIVATE nextmud_import)
    add_test(NAME dcl COMMAND dcl_tests)

    add_executable(zip_tests tests/zip.cpp)
    target_link_libraries(zip_tests PRIVATE nextmud_import)
    add_test(NAME zip COMMAND zip_tests)

    add_executable(source_tests tests/sources.cpp)
    target_link_libraries(source_tests PRIVATE nextmud_import ZLIB::ZLIB)
    add_dependencies(source_tests nextmud)
    target_compile_definitions(source_tests PRIVATE NEXTMUD_EXE="$<TARGET_FILE:nextmud>")
    add_test(NAME sources COMMAND source_tests)

    add_executable(btrieve_tests tests/btrieve.cpp)
    target_link_libraries(btrieve_tests PRIVATE nextmud_import)
    add_test(NAME btrieve COMMAND btrieve_tests)

    add_executable(world_tests tests/world.cpp)
    target_link_libraries(world_tests PRIVATE nextmud_import)
    add_test(NAME world COMMAND world_tests)

    add_executable(pack_tests tests/pack.cpp)
    target_link_libraries(pack_tests PRIVATE nextmud_import ZLIB::ZLIB)
    add_test(NAME pack COMMAND pack_tests)

    add_executable(explore_tests tests/explore.cpp)
    target_link_libraries(explore_tests PRIVATE nextmud_explore)
    add_test(NAME explore COMMAND explore_tests)
endif()
