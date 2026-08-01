cmake_minimum_required(VERSION 3.20)
project(ArchHTML VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(ARCHHTML_BUILD_TESTS "Build ArchHTML's test suite" ON)

add_library(arch_parser STATIC
    src/tokenizer.cpp
)
target_include_directories(arch_parser PUBLIC include)

add_executable(archhtml_tokenize tools/tokenize_main.cpp)
target_link_libraries(archhtml_tokenize PRIVATE arch_parser)

if(ARCHHTML_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
