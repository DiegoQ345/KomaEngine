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

    # 08-136 SkeletonProfile independence (pure, no window/GL/Assimp/Assets/Renderer/Editor)
    add_executable(KomaEngineRigIndependenceTests
        Pure/Rig/skeleton_profile_independence_test.cpp
    )
    target_compile_features(KomaEngineRigIndependenceTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineRigIndependenceTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineRigIndependenceTests PRIVATE KomaEngineRig)
    add_test(NAME KomaEngineRigIndependenceTests COMMAND KomaEngineRigIndependenceTests)
    set_tests_properties(KomaEngineRigIndependenceTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;rig;independence"
    )

    # 08-137 MotionClip canonical data model (pure, no window/GL/Assimp/Assets/Renderer/external formats)
    add_executable(KomaEngineMotionClipTests
        Pure/Animation/motion_clip_test.cpp
    )
    target_compile_features(KomaEngineMotionClipTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineMotionClipTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineMotionClipTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineMotionClipTests COMMAND KomaEngineMotionClipTests)
    set_tests_properties(KomaEngineMotionClipTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;motion"
    )

    # 08-138 MotionIO interfaces/registry/dummies (pure, no external tools/formats)
    add_executable(KomaEngineMotionIOTests
        Pure/MotionIO/motion_io_test.cpp
    )
    target_compile_features(KomaEngineMotionIOTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineMotionIOTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineMotionIOTests PRIVATE KomaEngineMotionIO)
    add_test(NAME KomaEngineMotionIOTests COMMAND KomaEngineMotionIOTests)
    set_tests_properties(KomaEngineMotionIOTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;motionio"
    )

    # 08-141 External process backend / NPZ import / MotionClip conversion
    add_executable(KomaEngineMotionExtractTestHelper
        Pure/MotionIO/motion_extract_test_helper.cpp
    )
    target_compile_features(KomaEngineMotionExtractTestHelper PRIVATE cxx_std_20)

    add_executable(KomaEngineMotionExtractBackendTests
        Pure/MotionIO/motion_extract_backend_test.cpp
    )
    target_compile_features(KomaEngineMotionExtractBackendTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineMotionExtractBackendTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineMotionExtractBackendTests PRIVATE KomaEngineMotionIO glm::glm)
    target_compile_definitions(KomaEngineMotionExtractBackendTests PRIVATE
        KOMA_MOTION_TEST_HELPER_PATH="$<TARGET_FILE:KomaEngineMotionExtractTestHelper>"
    )
    add_test(NAME KomaEngineMotionExtractBackendTests COMMAND KomaEngineMotionExtractBackendTests)
    set_tests_properties(KomaEngineMotionExtractBackendTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;motionio;motionextract"
    )

    # 08-141.1 Real end-to-end diagnostic (requires configured Python/MediaPipe env; not default CTest).
    add_executable(KomaEngineMotionExtractRealE2E
        Pure/MotionIO/motion_extract_real_e2e.cpp
    )
    target_compile_features(KomaEngineMotionExtractRealE2E PRIVATE cxx_std_20)
    target_include_directories(KomaEngineMotionExtractRealE2E PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineMotionExtractRealE2E PRIVATE KomaEngineMotionIO glm::glm)

    # 08-143 BVH parser/import/adapter
    add_executable(KomaEngineBvhMotionIOTests
        Pure/MotionIO/bvh_motion_io_test.cpp
    )
    target_compile_features(KomaEngineBvhMotionIOTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineBvhMotionIOTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineBvhMotionIOTests PRIVATE KomaEngineMotionIO glm::glm)
    add_test(NAME KomaEngineBvhMotionIOTests COMMAND KomaEngineBvhMotionIOTests)
    set_tests_properties(KomaEngineBvhMotionIOTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;motionio;bvh"
    )

    # 08-145 Coordinate normalization
    add_executable(KomaEngineMotionNormalizationTests
        Pure/MotionIO/motion_normalization_test.cpp
    )
    target_compile_features(KomaEngineMotionNormalizationTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineMotionNormalizationTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineMotionNormalizationTests PRIVATE KomaEngineMotionIO glm::glm)
    add_test(NAME KomaEngineMotionNormalizationTests COMMAND KomaEngineMotionNormalizationTests)
    set_tests_properties(KomaEngineMotionNormalizationTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;motionio;normalization"
    )

    # 08-144 GLB/Assimp -> MotionClip adapter (uses Engine/ModelImporter/Assimp)
    add_executable(KomaEngineGlbMotionIOTests
        Pure/MotionIO/glb_motion_io_test.cpp
    )
    target_compile_features(KomaEngineGlbMotionIOTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineGlbMotionIOTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
        ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/include
    )
    target_link_libraries(KomaEngineGlbMotionIOTests PRIVATE Engine glm::glm)
    add_test(NAME KomaEngineGlbMotionIOTests COMMAND KomaEngineGlbMotionIOTests)
    set_tests_properties(KomaEngineGlbMotionIOTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "motionio;glb;assets"
    )
endif()
