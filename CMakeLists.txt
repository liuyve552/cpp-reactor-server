cmake_minimum_required(VERSION 3.16)

project(CppReactorServer VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "CppReactorServer uses epoll/eventfd/timerfd and must be built on Linux or WSL.")
endif()

add_compile_options(-Wall -Wextra -Wpedantic)

include_directories(${PROJECT_SOURCE_DIR}/include)

file(GLOB SERVER_SOURCES CONFIGURE_DEPENDS
    ${PROJECT_SOURCE_DIR}/src/*.cpp
)

add_executable(reactor_server
    ${SERVER_SOURCES}
)

target_link_libraries(reactor_server PRIVATE pthread)

