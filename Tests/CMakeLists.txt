# Tests del motor KomaEngine.
# Se activan con: cmake -S . -B build/tests -DKOMA_BUILD_TESTS=ON
option(KOMA_BUILD_TESTS "Compilar las pruebas del motor" OFF)

if(KOMA_BUILD_TESTS)
    set(KOMA_TEST_TARGETS
        bone_hierarchy_test
        bone_inspector_test
        bone_inspector_transforms_test
        bone_inspector_axes_test
        bone_inspector_skin_weights_test
        skin_weight_visualization_test
        skin_weight_diagnostics_test
        rig_conventions_test
        reference_pose_test
        reference_pose_comparison_test
    )

    foreach(test_target IN LISTS KOMA_TEST_TARGETS)
        add_executable(${test_target} ${test_target}.cpp)
        target_link_libraries(${test_target} PRIVATE Engine)
        target_include_directories(${test_target} PRIVATE
            ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/include
        )
    endforeach()

    # Pure logic tests (no window, no GLFW, no GLAD, no OpenGL context).
    find_package(glm CONFIG REQUIRED)

    add_executable(KomaEnginePureTests
        Pure/main.cpp
        Pure/Rig/rig_pure_test.cpp
        Pure/Animation/animation_pure_test.cpp
        Pure/Rig/skeleton_profile_test.cpp
    )

    target_compile_features(KomaEnginePureTests PRIVATE cxx_std_20)

    target_include_directories(KomaEnginePureTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
        ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/include
    )

    # Pure tests intentionally do NOT link Engine/glfw/glad/assimp.
    # KomaEngineRig is an INTERFACE/header-only data-model target (no GL/Assets deps).
    target_link_libraries(KomaEnginePureTests PRIVATE glm::glm KomaEngineRig)

    add_test(NAME KomaEnginePureTests COMMAND KomaEnginePureTests)
    set_tests_properties(KomaEnginePureTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;rig;animation;rigdata"
    )

    # Isolation proof: Rig module compiles/links without Assets/Renderer/Editor/GLFW/GLAD/Assimp/Engine.
    add_executable(KomaEngineRigIsolationCheck
        Pure/RigData/rig_isolation_check.cpp
    )
    target_compile_features(KomaEngineRigIsolationCheck PRIVATE cxx_std_20)
    target_link_libraries(KomaEngineRigIsolationCheck PRIVATE KomaEngineRig)
    add_test(NAME KomaEngineRigIsolationCheck COMMAND KomaEngineRigIsolationCheck)
    set_tests_properties(KomaEngineRigIsolationCheck PROPERTIES LABELS "pure;rig;isolation")

    # Serialization tests (no window, no GLFW, no GLAD, no OpenGL). Depends on Rig + Serialization only.
    add_executable(KomaEngineRigSerializationTests
        Pure/Rig/skeleton_profile_serialization_test.cpp
    )
    target_compile_features(KomaEngineRigSerializationTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineRigSerializationTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineRigSerializationTests PRIVATE KomaEngineRigSerialization nlohmann_json)
    add_test(NAME KomaEngineRigSerializationTests COMMAND KomaEngineRigSerializationTests)
    set_tests_properties(KomaEngineRigSerializationTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;rig;serialization"
    )

    # Cross-process persistence proof (Writer/Reader separate processes).
    add_executable(KomaEngineRigSerProcess
        Pure/Rig/skeleton_profile_ser_process.cpp
    )
    target_compile_features(KomaEngineRigSerProcess PRIVATE cxx_std_20)
    target_include_directories(KomaEngineRigSerProcess PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineRigSerProcess PRIVATE KomaEngineRigSerialization)
    add_test(NAME KomaEngineRigSerWriter COMMAND KomaEngineRigSerProcess --write "${CMAKE_CURRENT_BINARY_DIR}/ser_process.json")
    add_test(NAME KomaEngineRigSerReader COMMAND KomaEngineRigSerProcess --read "${CMAKE_CURRENT_BINARY_DIR}/ser_process.json")
    set_tests_properties(KomaEngineRigSerWriter PROPERTIES FIXTURES_SETUP serproc LABELS "pure;rig;serialization")
    set_tests_properties(KomaEngineRigSerReader PROPERTIES FIXTURES_REQUIRED serproc LABELS "pure;rig;serialization")
endif()
