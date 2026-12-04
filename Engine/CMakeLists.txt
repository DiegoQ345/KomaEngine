find_package(glfw3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(assimp CONFIG REQUIRED)

add_subdirectory(Rig)
add_subdirectory(Animation)
add_subdirectory(MotionIO)

add_library(glad STATIC
    ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/src/gl.c
)

target_include_directories(glad PUBLIC
    ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/include
)

# Engine
add_library(Engine STATIC
    Assets/AssetManager.cpp
    Assets/Import/ModelImporter.cpp
    Core/Application.cpp
    Core/AssetPaths.cpp
    Core/Camera.cpp
    Core/CameraController.cpp
    Core/GameObject.cpp
    Core/Logger.cpp
    Core/Scene.cpp
    Core/Transform.cpp
    Platform/Input/Input.cpp
    Platform/Window/Window.cpp
    Renderer/OpenGL/IndexBuffer.cpp
    Renderer/OpenGL/Material.cpp
    Renderer/OpenGL/CubeMapTexture.cpp
    Renderer/OpenGL/DebugLineRenderer.cpp
    Renderer/OpenGL/Mesh.cpp
    Renderer/OpenGL/ModelRenderer.cpp
    Renderer/OpenGL/Renderer.cpp
    Renderer/OpenGL/Shader.cpp
    Renderer/OpenGL/ShadowMap.cpp
    Renderer/OpenGL/SkinnedMeshGpuData.cpp
    Renderer/OpenGL/SkinningMatrices.cpp
    Renderer/OpenGL/Skybox.cpp
    Renderer/OpenGL/Texture2D.cpp
    Renderer/OpenGL/VertexArray.cpp
    Renderer/OpenGL/VertexBuffer.cpp
    MotionIO/GlbMotionAdapter.cpp
)

target_include_directories(Engine PRIVATE
    ${PROJECT_SOURCE_DIR}/Dependencies
)

target_include_directories(Engine PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(Engine
    PUBLIC
        glfw
        glm::glm
        KomaEngineMotionIO
    PRIVATE
        glad
        assimp::assimp
)
