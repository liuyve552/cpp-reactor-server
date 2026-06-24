cmake_minimum_required(VERSION 3.16)

project(CppReactorServer VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include_directories(${PROJECT_SOURCE_DIR}/include)

if(WIN32)
    add_compile_options(/W4 /permissive-)
    add_executable(reactor_server_windows
        ${PROJECT_SOURCE_DIR}/src_windows/WindowsReactorServer.cpp
        ${PROJECT_SOURCE_DIR}/src/Http.cpp
        ${PROJECT_SOURCE_DIR}/src/ThreadPool.cpp
    )
    target_link_libraries(reactor_server_windows PRIVATE ws2_32)
else()
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "The epoll reactor target must be built on Linux or WSL. On Windows, use reactor_server_windows.")
    endif()
    add_compile_options(-Wall -Wextra -Wpedantic)
    file(GLOB SERVER_SOURCES CONFIGURE_DEPENDS
        ${PROJECT_SOURCE_DIR}/src/*.cpp
    )
    add_executable(reactor_server
        ${SERVER_SOURCES}
    )
    target_link_libraries(reactor_server PRIVATE pthread)
endif()