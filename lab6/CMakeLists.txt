cmake_minimum_required(VERSION 3.15)
project(Lab6_Coroutines)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

add_executable(Lab6_Coroutines main.cpp)