add_library(KomaEngineAnimation INTERFACE)

target_compile_features(KomaEngineAnimation INTERFACE cxx_std_20)

target_include_directories(KomaEngineAnimation INTERFACE
    ${PROJECT_SOURCE_DIR}/Engine
)

target_link_libraries(KomaEngineAnimation INTERFACE
    glm::glm
    KomaEngineRig
)
