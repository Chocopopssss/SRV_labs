cmake_minimum_required(VERSION 3.15)
project(Lab7_Sockets)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

add_executable(UDPServer udp_server.cpp)
target_link_libraries(UDPServer ws2_32)

add_executable(UDPClient udp_client.cpp)
target_link_libraries(UDPClient ws2_32)

add_executable(TCPServer tcp_server.cpp)
target_link_libraries(TCPServer ws2_32)

add_executable(TCPClient tcp_client.cpp)
target_link_libraries(TCPClient ws2_32)