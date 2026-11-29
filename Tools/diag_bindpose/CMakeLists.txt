cmake_minimum_required(VERSION 3.20)
project(diag_bindpose LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(glm CONFIG REQUIRED)
find_package(assimp CONFIG REQUIRED)

# Build a minimal subset by adding Engine sources we need? Easier: compile ModelImporter + deps via Engine lib is messy.
# Instead, add sources directly relative to repo.
set(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

add_executable(diag_bindpose
    main.cpp
    node_globals.cpp
    ${REPO_ROOT}/Engine/Assets/Import/ModelImporter.cpp
    ${REPO_ROOT}/Engine/Core/Logger.cpp
    ${REPO_ROOT}/Engine/Core/AssetPaths.cpp
    ${REPO_ROOT}/Engine/Renderer/OpenGL/Mesh.cpp
    ${REPO_ROOT}/Engine/Renderer/OpenGL/VertexArray.cpp
    ${REPO_ROOT}/Engine/Renderer/OpenGL/VertexBuffer.cpp
    ${REPO_ROOT}/Engine/Renderer/OpenGL/IndexBuffer.cpp
)

target_include_directories(diag_bindpose PRIVATE
    ${REPO_ROOT}
    ${REPO_ROOT}/Engine
    ${REPO_ROOT}/Dependencies
    ${REPO_ROOT}/Dependencies/GLAD/include
)

target_link_libraries(diag_bindpose PRIVATE glm::glm assimp::assimp)
