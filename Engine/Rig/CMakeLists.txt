# KomaEngine Rig module - data model only.
# Depends only on Core (layering). Header-only, no GL/Assets/Renderer/Assimp deps.
add_library(KomaEngineRig INTERFACE)

target_include_directories(KomaEngineRig INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine
)

target_compile_features(KomaEngineRig INTERFACE cxx_std_20)

add_subdirectory(Serialization)
