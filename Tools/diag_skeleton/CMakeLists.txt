cmake_minimum_required(VERSION 3.20)
project(diag_skeleton LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(assimp CONFIG REQUIRED)

add_executable(diag_skeleton main.cpp)
target_link_libraries(diag_skeleton PRIVATE assimp::assimp)