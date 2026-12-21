cmake_minimum_required(VERSION 3.15)
project(lab_lockfree LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(lab_lockfree
    main.cpp
    position.hpp
    validator.hpp
    lock_free_stack.hpp
)

if (MSVC)
    target_compile_options(lab_lockfree PRIVATE /W4)
else()
    target_compile_options(lab_lockfree PRIVATE -Wall -Wextra -Wpedantic)
endif()