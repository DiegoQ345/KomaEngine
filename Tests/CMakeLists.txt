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
endif()
