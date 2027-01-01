cmake_minimum_required(VERSION 3.20)
project(NextMUD LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(nextmud_import STATIC src/installshield.cpp)
target_include_directories(nextmud_import PUBLIC src)

include(CTest)
if(BUILD_TESTING)
    add_executable(archive_tests tests/installshield.cpp)
    target_link_libraries(archive_tests PRIVATE nextmud_import)
    add_test(NAME installshield COMMAND archive_tests)
endif()
