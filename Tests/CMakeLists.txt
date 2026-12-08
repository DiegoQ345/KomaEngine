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
        two_bone_ik_yanagi_test
        rig_semantic_pose_extractor_test
        bind_pose_verification_test
    )

    foreach(test_target IN LISTS KOMA_TEST_TARGETS)
        add_executable(${test_target} ${test_target}.cpp)
        target_link_libraries(${test_target} PRIVATE Engine)
        target_include_directories(${test_target} PRIVATE
            ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/include
            ${PROJECT_SOURCE_DIR}/Tests
        )
    endforeach()

    add_test(NAME KomaEngineRigSemanticPoseExtractorTests COMMAND rig_semantic_pose_extractor_test)
    set_tests_properties(KomaEngineRigSemanticPoseExtractorTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    add_test(NAME KomaEngineBindPoseVerificationTests COMMAND bind_pose_verification_test)
    set_tests_properties(KomaEngineBindPoseVerificationTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "runtime;assets;rig"
    )

    # 08-169 Yanagi visual deformation diagnostic (manual, renders+captures 6 semantic poses)
    add_executable(yanagi_visual_deformation_diag yanagi_visual_deformation_diag.cpp)
    target_link_libraries(yanagi_visual_deformation_diag PRIVATE Engine)
    target_include_directories(yanagi_visual_deformation_diag PRIVATE
        ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/include
        ${PROJECT_SOURCE_DIR}/Tests
    )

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

    # 08-174 skeleton sockets (pure, no window/GL). Rig + Serialization.
    add_executable(KomaEngineSkeletonSocketTests
        Pure/Rig/skeleton_socket_test.cpp
    )
    target_compile_features(KomaEngineSkeletonSocketTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineSkeletonSocketTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineSkeletonSocketTests PRIVATE KomaEngineRigSerialization nlohmann_json glm::glm)
    add_test(NAME KomaEngineSkeletonSocketTests COMMAND KomaEngineSkeletonSocketTests)
    set_tests_properties(KomaEngineSkeletonSocketTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;rig;serialization;sockets"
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

    # 08-151 SemanticPose (role-keyed pose, pure)
    add_executable(KomaEngineSemanticPoseTests
        Pure/Animation/semantic_pose_test.cpp
    )
    target_compile_features(KomaEngineSemanticPoseTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineSemanticPoseTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineSemanticPoseTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineSemanticPoseTests COMMAND KomaEngineSemanticPoseTests)
    set_tests_properties(KomaEngineSemanticPoseTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    # 08-152 SemanticPose retargeting from BVH/GLB local rotations (pure, deterministic)
    add_executable(KomaEngineSemanticPoseRetargetTests
        Pure/Animation/semantic_pose_retarget_test.cpp
    )
    target_compile_features(KomaEngineSemanticPoseRetargetTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineSemanticPoseRetargetTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineSemanticPoseRetargetTests PRIVATE glm::glm KomaEngineRig KomaEngineMotionIO)
    add_test(NAME KomaEngineSemanticPoseRetargetTests COMMAND KomaEngineSemanticPoseRetargetTests)
    set_tests_properties(KomaEngineSemanticPoseRetargetTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;motionio;retarget"
    )

    # 08-153 Position-based retargeting (3D positions -> SemanticPose local deltas, pure)
    add_executable(KomaEnginePositionRetargetTests
        Pure/Animation/position_retarget_test.cpp
    )
    target_compile_features(KomaEnginePositionRetargetTests PRIVATE cxx_std_20)
    target_include_directories(KomaEnginePositionRetargetTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEnginePositionRetargetTests PRIVATE glm::glm KomaEngineRig KomaEngineMotionIO)
    add_test(NAME KomaEnginePositionRetargetTests COMMAND KomaEnginePositionRetargetTests)
    set_tests_properties(KomaEnginePositionRetargetTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;motionio;retarget"
    )

    # 08-154 Motion proportion/segment-length adjustment (pure)
    add_executable(KomaEngineProportionAdjustTests
        Pure/Animation/proportion_adjust_test.cpp
    )
    target_compile_features(KomaEngineProportionAdjustTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineProportionAdjustTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineProportionAdjustTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineProportionAdjustTests COMMAND KomaEngineProportionAdjustTests)
    set_tests_properties(KomaEngineProportionAdjustTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;retarget"
    )

    # 08-155 Root motion control (pure)
    add_executable(KomaEngineRootMotionTests
        Pure/Animation/root_motion_test.cpp
        ${PROJECT_SOURCE_DIR}/Engine/Core/Transform.cpp
    )
    target_compile_features(KomaEngineRootMotionTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineRootMotionTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineRootMotionTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineRootMotionTests COMMAND KomaEngineRootMotionTests)
    set_tests_properties(KomaEngineRootMotionTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;retarget"
    )

    # 08-156 Two-Bone IK (pure, semantic)
    add_executable(KomaEngineTwoBoneIKTests
        Pure/Animation/two_bone_ik_test.cpp
    )
    target_compile_features(KomaEngineTwoBoneIKTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineTwoBoneIKTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineTwoBoneIKTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineTwoBoneIKTests COMMAND KomaEngineTwoBoneIKTests)
    set_tests_properties(KomaEngineTwoBoneIKTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    # 08-157 Semantic constraints (pure)
    add_executable(KomaEngineSemanticConstraintsTests
        Pure/Animation/semantic_constraints_test.cpp
    )
    target_compile_features(KomaEngineSemanticConstraintsTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineSemanticConstraintsTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineSemanticConstraintsTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineSemanticConstraintsTests COMMAND KomaEngineSemanticConstraintsTests)
    set_tests_properties(KomaEngineSemanticConstraintsTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    # 08-158 Leg IK / ground contact (pure)
    add_executable(KomaEngineLegIKTests
        Pure/Animation/leg_ik_test.cpp
    )
    target_compile_features(KomaEngineLegIKTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineLegIKTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineLegIKTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineLegIKTests COMMAND KomaEngineLegIKTests)
    set_tests_properties(KomaEngineLegIKTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    # 08-159 Mobility layer (semantic motion sources + controller/mixer, pure)
    add_executable(KomaEngineMobilityLayerTests
        Pure/Animation/mobility_layer_test.cpp
    )
    target_compile_features(KomaEngineMobilityLayerTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineMobilityLayerTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineMobilityLayerTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineMobilityLayerTests COMMAND KomaEngineMobilityLayerTests)
    set_tests_properties(KomaEngineMobilityLayerTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    # 08-160 Motion sources (imported/procedural/manual, pure)
    add_executable(KomaEngineMotionSourcesTests
        Pure/Animation/motion_sources_test.cpp
    )
    target_compile_features(KomaEngineMotionSourcesTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineMotionSourcesTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineMotionSourcesTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineMotionSourcesTests COMMAND KomaEngineMotionSourcesTests)
    set_tests_properties(KomaEngineMotionSourcesTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    # 08-162 Layered animation + body-group masks (pure)
    add_executable(KomaEngineLayeredAnimationTests
        Pure/Animation/layered_animation_test.cpp
    )
    target_compile_features(KomaEngineLayeredAnimationTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineLayeredAnimationTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineLayeredAnimationTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineLayeredAnimationTests COMMAND KomaEngineLayeredAnimationTests)
    set_tests_properties(KomaEngineLayeredAnimationTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    # 08-163 CharacterAnimationController (pure logic, links Engine for Animation/Logger dependencies)
    add_executable(KomaEngineCharacterAnimationControllerTests
        Pure/Animation/character_animation_controller_test.cpp
    )
    target_compile_features(KomaEngineCharacterAnimationControllerTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineCharacterAnimationControllerTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
        ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/include
    )
    target_link_libraries(KomaEngineCharacterAnimationControllerTests PRIVATE Engine glm::glm)
    add_test(NAME KomaEngineCharacterAnimationControllerTests COMMAND KomaEngineCharacterAnimationControllerTests)
    set_tests_properties(KomaEngineCharacterAnimationControllerTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "animation"
    )

    # 08-164 SemanticPoseApplier (SemanticPose -> rig local transforms, pure)
    add_executable(KomaEngineSemanticPoseApplierTests
        Pure/Animation/semantic_pose_applier_test.cpp
    )
    target_compile_features(KomaEngineSemanticPoseApplierTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineSemanticPoseApplierTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
        ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/include
    )
    target_link_libraries(KomaEngineSemanticPoseApplierTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineSemanticPoseApplierTests COMMAND KomaEngineSemanticPoseApplierTests)
    set_tests_properties(KomaEngineSemanticPoseApplierTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    # 08-166 Twist distribution (pure)
    add_executable(KomaEngineTwistDistributionTests
        Pure/Animation/twist_distribution_test.cpp
    )
    target_compile_features(KomaEngineTwistDistributionTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineTwistDistributionTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
        ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/include
    )
    target_link_libraries(KomaEngineTwistDistributionTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineTwistDistributionTests COMMAND KomaEngineTwistDistributionTests)
    set_tests_properties(KomaEngineTwistDistributionTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    # 08-167 Corrective bone drivers (pure)
    add_executable(KomaEngineCorrectiveBoneDriverTests
        Pure/Animation/corrective_bone_driver_test.cpp
    )
    target_compile_features(KomaEngineCorrectiveBoneDriverTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineCorrectiveBoneDriverTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
        ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/include
    )
    target_link_libraries(KomaEngineCorrectiveBoneDriverTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineCorrectiveBoneDriverTests COMMAND KomaEngineCorrectiveBoneDriverTests)
    set_tests_properties(KomaEngineCorrectiveBoneDriverTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    # 08-170 PosePipeline (pure orchestration)
    add_executable(KomaEnginePosePipelineTests
        Pure/Animation/pose_pipeline_test.cpp
    )
    target_compile_features(KomaEnginePosePipelineTests PRIVATE cxx_std_20)
    target_include_directories(KomaEnginePosePipelineTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEnginePosePipelineTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEnginePosePipelineTests COMMAND KomaEnginePosePipelineTests)
    set_tests_properties(KomaEnginePosePipelineTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    # 08-172 Secondary motion solver (pure, spring-damper, fixed timestep)
    add_executable(KomaEngineSecondaryMotionSolverTests
        Pure/Animation/secondary_motion_solver_test.cpp
    )
    target_compile_features(KomaEngineSecondaryMotionSolverTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineSecondaryMotionSolverTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineSecondaryMotionSolverTests PRIVATE glm::glm KomaEngineRig)
    add_test(NAME KomaEngineSecondaryMotionSolverTests COMMAND KomaEngineSecondaryMotionSolverTests)
    set_tests_properties(KomaEngineSecondaryMotionSolverTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
    )

    # 08-173 Secondary motion integration (local->global->palette pipeline)
    add_executable(KomaEngineSecondaryMotionIntegrationTests
        Pure/Animation/secondary_motion_integration_test.cpp
    )
    target_compile_features(KomaEngineSecondaryMotionIntegrationTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineSecondaryMotionIntegrationTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
        ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/include
    )
    target_link_libraries(KomaEngineSecondaryMotionIntegrationTests PRIVATE glm::glm KomaEngineRig Engine)
    add_test(NAME KomaEngineSecondaryMotionIntegrationTests COMMAND KomaEngineSecondaryMotionIntegrationTests)

    # 08-173G hair coverage config (partition, no-overlap)
    add_executable(KomaEngineSecondaryMotionHairCoverageConfigTests
        Pure/Animation/secondary_motion_hair_coverage_config_test.cpp
    )
    target_compile_features(KomaEngineSecondaryMotionHairCoverageConfigTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineSecondaryMotionHairCoverageConfigTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
        ${PROJECT_SOURCE_DIR}/Dependencies/GLAD/include
    )
    target_link_libraries(KomaEngineSecondaryMotionHairCoverageConfigTests PRIVATE glm::glm KomaEngineRig Engine)

    add_test(NAME KomaEngineSecondaryMotionHairCoverageConfigTests COMMAND KomaEngineSecondaryMotionHairCoverageConfigTests)



    set_tests_properties(KomaEngineSecondaryMotionIntegrationTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;animation;rig"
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

    # 08-146 Units/body scale/temporal resampling
    add_executable(KomaEngineMotionTemporalScaleTests
        Pure/MotionIO/motion_temporal_scale_test.cpp
    )
    target_compile_features(KomaEngineMotionTemporalScaleTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineMotionTemporalScaleTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineMotionTemporalScaleTests PRIVATE KomaEngineMotionIO glm::glm)
    add_test(NAME KomaEngineMotionTemporalScaleTests COMMAND KomaEngineMotionTemporalScaleTests)
    set_tests_properties(KomaEngineMotionTemporalScaleTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;motionio;normalization;resampling"
    )

    # 08-147 Motion cleanup/correction
    add_executable(KomaEngineMotionCleanupTests
        Pure/MotionIO/motion_cleanup_test.cpp
    )
    target_compile_features(KomaEngineMotionCleanupTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineMotionCleanupTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineMotionCleanupTests PRIVATE KomaEngineMotionIO glm::glm)
    add_test(NAME KomaEngineMotionCleanupTests COMMAND KomaEngineMotionCleanupTests)
    set_tests_properties(KomaEngineMotionCleanupTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;motionio;cleanup"
    )

    # 08-148 Motion edit/inspection non-destructive operations
    add_executable(KomaEngineMotionEditTests
        Pure/MotionIO/motion_edit_test.cpp
    )
    target_compile_features(KomaEngineMotionEditTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineMotionEditTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineMotionEditTests PRIVATE KomaEngineMotionIO glm::glm)
    add_test(NAME KomaEngineMotionEditTests COMMAND KomaEngineMotionEditTests)
    set_tests_properties(KomaEngineMotionEditTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;motionio;edit"
    )

    # 08-149 MotionClip internal binary format (.komamotion)
    add_executable(KomaEngineMotionClipSerializerTests
        Pure/MotionIO/motion_clip_serializer_test.cpp
    )
    target_compile_features(KomaEngineMotionClipSerializerTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineMotionClipSerializerTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineMotionClipSerializerTests PRIVATE KomaEngineMotionIO glm::glm)
    add_test(NAME KomaEngineMotionClipSerializerTests COMMAND KomaEngineMotionClipSerializerTests)
    set_tests_properties(KomaEngineMotionClipSerializerTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;motionio;serialization"
    )

    # 08-150 SourceProfile (source joint -> semantic role mapping)
    add_executable(KomaEngineSourceProfileTests
        Pure/MotionIO/source_profile_test.cpp
    )
    target_compile_features(KomaEngineSourceProfileTests PRIVATE cxx_std_20)
    target_include_directories(KomaEngineSourceProfileTests PRIVATE
        ${PROJECT_SOURCE_DIR}/Engine
        ${PROJECT_SOURCE_DIR}/Tests
    )
    target_link_libraries(KomaEngineSourceProfileTests PRIVATE KomaEngineMotionIO glm::glm)
    add_test(NAME KomaEngineSourceProfileTests COMMAND KomaEngineSourceProfileTests)
    set_tests_properties(KomaEngineSourceProfileTests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        LABELS "pure;motionio;rig;mapping"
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
