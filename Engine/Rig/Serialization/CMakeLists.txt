# KomaEngine Rig Serialization module.
# Depends on KomaEngineRig (data model). Uses vendored nlohmann/json privately.
# KomaEngineRig itself must NOT depend on nlohmann/json.

add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE ${PROJECT_SOURCE_DIR}/Dependencies)

add_library(KomaEngineRigSerialization STATIC
    SkeletonProfileSerializer.cpp
)

target_compile_features(KomaEngineRigSerialization PUBLIC cxx_std_20)

target_include_directories(KomaEngineRigSerialization PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine
)

# nlohmann_json is PRIVATE to keep it out of KomaEngineRig and consumers' link interface.
target_link_libraries(KomaEngineRigSerialization
    PUBLIC KomaEngineRig
    PRIVATE nlohmann_json
)
