cmake_minimum_required(VERSION 3.25)

project(Morphogen VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(MORPHOGEN_ENABLE_CUDA AUTO CACHE STRING "Build the CUDA backend: ON, OFF or AUTO")
set_property(CACHE MORPHOGEN_ENABLE_CUDA PROPERTY STRINGS ON OFF AUTO)
option(MORPHOGEN_BUILD_VIEWER "Build the GLFW/OpenGL viewer" ON)
option(MORPHOGEN_BUILD_TESTS "Build the doctest suites" ON)
option(MORPHOGEN_WARNINGS_AS_ERRORS "Treat compiler warnings as errors (CI)" OFF)
set(MORPHOGEN_BOUNDS_CHECKS AUTO CACHE STRING "Bounds-check Grid at(): ON, OFF or AUTO (Debug only)")
set_property(CACHE MORPHOGEN_BOUNDS_CHECKS PROPERTY STRINGS ON OFF AUTO)
if(NOT MORPHOGEN_BOUNDS_CHECKS MATCHES "^(ON|OFF|AUTO)$")
    message(FATAL_ERROR "MORPHOGEN_BOUNDS_CHECKS must be ON, OFF or AUTO, got '${MORPHOGEN_BOUNDS_CHECKS}'")
endif()

# CUDA is only resolved here; enable_language(CUDA) arrives with the GPU backend (P10.1).
set(MORPHOGEN_CUDA_ENABLED OFF)
if(MORPHOGEN_ENABLE_CUDA STREQUAL "AUTO" OR MORPHOGEN_ENABLE_CUDA STREQUAL "ON")
    include(CheckLanguage)
    check_language(CUDA)
    if(CMAKE_CUDA_COMPILER)
        set(MORPHOGEN_CUDA_ENABLED ON)
    elseif(MORPHOGEN_ENABLE_CUDA STREQUAL "ON")
        message(FATAL_ERROR "MORPHOGEN_ENABLE_CUDA=ON but no CUDA compiler was found")
    endif()
elseif(NOT MORPHOGEN_ENABLE_CUDA STREQUAL "OFF")
    message(FATAL_ERROR "MORPHOGEN_ENABLE_CUDA must be ON, OFF or AUTO, got '${MORPHOGEN_ENABLE_CUDA}'")
endif()
message(STATUS "Morphogen: CUDA ${MORPHOGEN_CUDA_ENABLED} (MORPHOGEN_ENABLE_CUDA=${MORPHOGEN_ENABLE_CUDA}), "
               "viewer ${MORPHOGEN_BUILD_VIEWER}, tests ${MORPHOGEN_BUILD_TESTS}, "
               "bounds checks ${MORPHOGEN_BOUNDS_CHECKS}")

include(cmake/Dependencies.cmake)

add_library(morphogen_warnings INTERFACE)
if(MSVC)
    target_compile_options(morphogen_warnings INTERFACE /W4 $<$<BOOL:${MORPHOGEN_WARNINGS_AS_ERRORS}>:/WX>)
else()
    target_compile_options(morphogen_warnings INTERFACE -Wall -Wextra $<$<BOOL:${MORPHOGEN_WARNINGS_AS_ERRORS}>:-Werror>)
endif()

# Core: headless library. No OpenGL, no CUDA. Its PUBLIC include root src/ is the only include root:
# every target includes as "core/...", "viewer/..." and so on.
configure_file(cmake/VersionConfig.h.in ${PROJECT_BINARY_DIR}/generated/core/VersionConfig.h @ONLY)
add_library(morphogen_core STATIC
    src/core/Version.cpp
    src/core/Colormap.cpp
    src/core/Png.cpp
    src/core/DebugPattern.cpp
    src/core/Envelope.cpp
    src/core/Scene.cpp
    src/core/Voxelize.cpp
    src/core/FeatureCheck.cpp
    src/core/Metrics.cpp
    src/core/JsonReader.cpp
    src/core/Constraints.cpp
    src/core/Evaluation.cpp
)
target_include_directories(morphogen_core
    PUBLIC src
    PRIVATE ${PROJECT_BINARY_DIR}/generated
)
target_link_libraries(morphogen_core
    PUBLIC nlohmann_json::nlohmann_json
    PRIVATE morphogen_warnings morphogen::stb
)
if(MORPHOGEN_BOUNDS_CHECKS STREQUAL "AUTO")
    target_compile_definitions(morphogen_core PUBLIC MORPHOGEN_BOUNDS_CHECKS=$<IF:$<CONFIG:Debug>,1,0>)
elseif(MORPHOGEN_BOUNDS_CHECKS STREQUAL "ON")
    target_compile_definitions(morphogen_core PUBLIC MORPHOGEN_BOUNDS_CHECKS=1)
else()
    target_compile_definitions(morphogen_core PUBLIC MORPHOGEN_BOUNDS_CHECKS=0)
endif()

add_library(morphogen_domains STATIC
    src/domains/architecture/Design.cpp
    src/domains/architecture/DesignIO.cpp
    src/domains/architecture/Realize.cpp
    src/domains/architecture/Validate.cpp
    src/domains/architecture/PlanMetrics.cpp
    src/domains/architecture/Circulation.cpp
    src/domains/architecture/Cost.cpp
    src/domains/architecture/BuildScene.cpp
    src/domains/architecture/PlanView.cpp
)
target_link_libraries(morphogen_domains
    PUBLIC morphogen_core
    PRIVATE morphogen_warnings
)

# CLI: JSON to stdout only, logs to stderr.
add_executable(morphogen-cli
    src/cli/main.cpp
)
target_link_libraries(morphogen-cli PRIVATE morphogen_core morphogen_domains morphogen_warnings)

if(MORPHOGEN_BUILD_VIEWER)
    find_package(OpenGL REQUIRED)
    add_executable(morphogen_viewer
        src/viewer/main.cpp
        src/viewer/Engine.cpp
        src/viewer/Renderer.cpp
        src/viewer/Window.cpp
    )
    target_link_libraries(morphogen_viewer PRIVATE morphogen_core glfw OpenGL::GL morphogen_warnings)
endif()

if(MORPHOGEN_BUILD_TESTS)
    enable_testing()
    add_executable(morphogen_tests
        tests/test_main.cpp
        tests/gate_p0.cpp
        tests/core/test_vec3.cpp
        tests/core/test_grid.cpp
        tests/core/test_colormap.cpp
        tests/core/test_image_png.cpp
        tests/core/test_envelope.cpp
        tests/core/test_debug_pattern.cpp
        tests/core/test_sdf.cpp
        tests/core/test_voxelize.cpp
        tests/core/test_feature_check.cpp
        tests/core/test_voxel_volume.cpp
        tests/core/test_scene_slice.cpp
        tests/core/test_metrics.cpp
        tests/core/test_constraints.cpp
        tests/core/test_evaluation.cpp
        tests/domains/architecture/test_design.cpp
        tests/domains/architecture/test_design_io.cpp
        tests/domains/architecture/test_realize.cpp
        tests/domains/architecture/test_validate.cpp
        tests/domains/architecture/test_golden_designs.cpp
        tests/domains/architecture/test_layout_property.cpp
        tests/domains/architecture/test_plan_metrics.cpp
        tests/domains/architecture/test_circulation.cpp
        tests/domains/architecture/test_cost.cpp
        tests/domains/architecture/test_build_scene.cpp
        tests/domains/architecture/test_plan_view.cpp
        tests/domains/architecture/test_golden_metrics.cpp
    )
    target_include_directories(morphogen_tests PRIVATE ${PROJECT_BINARY_DIR}/generated)
    target_link_libraries(morphogen_tests PRIVATE morphogen_core morphogen_domains doctest::doctest morphogen_warnings)
    # doctest (2.4.11 and 2.4.12) forward-declares std::ostream; MSVC 19.44 then cannot print std::string_view in CHECKs.
    target_compile_definitions(morphogen_tests PRIVATE DOCTEST_CONFIG_USE_STD_HEADERS)
    target_compile_definitions(morphogen_tests PRIVATE MORPHOGEN_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data")
    target_compile_definitions(morphogen_tests PRIVATE MORPHOGEN_TEST_OUTPUT_DIR="${PROJECT_BINARY_DIR}/test_output")

    # One ctest entry per gate: ctest -L gate_pN runs exactly that doctest suite.
    add_test(NAME gate_p0 COMMAND morphogen_tests --test-suite=gate_p0)
    set_tests_properties(gate_p0 PROPERTIES LABELS gate_p0)
    add_test(NAME gate_p1 COMMAND morphogen_tests --test-suite=gate_p1)
    set_tests_properties(gate_p1 PROPERTIES LABELS gate_p1)
    add_test(NAME gate_p1_cli COMMAND morphogen-cli debug-pattern --out ${PROJECT_BINARY_DIR}/debug_pattern.png)
    set_tests_properties(gate_p1_cli PROPERTIES LABELS gate_p1 PASS_REGULAR_EXPRESSION "\"ok\":true")
    add_test(NAME gate_p2 COMMAND morphogen_tests --test-suite=gate_p2)
    set_tests_properties(gate_p2 PROPERTIES LABELS gate_p2)
    add_test(NAME gate_p3 COMMAND morphogen_tests --test-suite=gate_p3)
    set_tests_properties(gate_p3 PROPERTIES LABELS gate_p3)
    add_test(NAME gate_p4 COMMAND morphogen_tests --test-suite=gate_p4)
    set_tests_properties(gate_p4 PROPERTIES LABELS gate_p4)
    set(MORPHOGEN_ARCH_DATA ${PROJECT_SOURCE_DIR}/tests/data/architecture)
    add_test(NAME gate_p4_cli_validate_valid COMMAND morphogen-cli validate ${MORPHOGEN_ARCH_DATA}/appendix_a_connected.json)
    set_tests_properties(gate_p4_cli_validate_valid PROPERTIES LABELS gate_p4
        PASS_REGULAR_EXPRESSION "\"data\":{\"valid\":true},\"errors\":\\[\\],\"ok\":true")
    add_test(NAME gate_p4_cli_validate_invalid COMMAND morphogen-cli validate ${MORPHOGEN_ARCH_DATA}/appendix_a.json)
    set_tests_properties(gate_p4_cli_validate_invalid PROPERTIES LABELS gate_p4
        PASS_REGULAR_EXPRESSION "\"valid\":false.*\"code\":\"UNREACHABLE_ROOM\",\"hint\":[^}]*\"path\":\"/layout/b/b\"")
    add_test(NAME gate_p4_cli_validate_invalid_exit COMMAND morphogen-cli validate ${MORPHOGEN_ARCH_DATA}/appendix_a.json)
    set_tests_properties(gate_p4_cli_validate_invalid_exit PROPERTIES LABELS gate_p4)
    add_test(NAME gate_p4_cli_realize COMMAND morphogen-cli realize ${MORPHOGEN_ARCH_DATA}/appendix_a_connected.json)
    set_tests_properties(gate_p4_cli_realize PROPERTIES LABELS gate_p4
        PASS_REGULAR_EXPRESSION "\"walls\":\\[{.*\"ok\":true")
    add_test(NAME gate_p4_cli_bad_json COMMAND morphogen-cli validate ${MORPHOGEN_ARCH_DATA}/broken.json)
    set_tests_properties(gate_p4_cli_bad_json PROPERTIES LABELS gate_p4
        PASS_REGULAR_EXPRESSION "\"code\":\"BAD_JSON\"")
    add_test(NAME gate_p4_cli_read_failed COMMAND morphogen-cli realize ${MORPHOGEN_ARCH_DATA}/does_not_exist.json)
    set_tests_properties(gate_p4_cli_read_failed PROPERTIES LABELS gate_p4
        PASS_REGULAR_EXPRESSION "\"code\":\"READ_FAILED\"")
    add_test(NAME gate_p5 COMMAND morphogen_tests --test-suite=gate_p5
        "--test-case-exclude=P5.7 the SDF scene*")
    set_tests_properties(gate_p5 PROPERTIES LABELS gate_p5)
    add_test(NAME gate_p5_scene_agreement COMMAND morphogen_tests --test-suite=gate_p5
        "--test-case=P5.7 the SDF scene*")
    set_tests_properties(gate_p5_scene_agreement PROPERTIES LABELS "gate_p5;slow")
    set(MORPHOGEN_CONSTRAINT_DATA ${PROJECT_SOURCE_DIR}/tests/data/constraints)
    add_test(NAME gate_p5_cli_evaluate COMMAND morphogen-cli evaluate ${MORPHOGEN_ARCH_DATA}/four_rooms_m.json)
    set_tests_properties(gate_p5_cli_evaluate PROPERTIES LABELS gate_p5
        PASS_REGULAR_EXPRESSION "\"evaluation\":null,\"metrics\":{.*\"total_area\":{\"unit\":\"m2\",\"value\":80.0}.*\"valid\":true},\"errors\":\\[\\],\"ok\":true")
    add_test(NAME gate_p5_cli_constraints COMMAND morphogen-cli evaluate ${MORPHOGEN_ARCH_DATA}/four_rooms_m.json
        --constraints ${MORPHOGEN_ARCH_DATA}/four_rooms_constraints.json)
    set_tests_properties(gate_p5_cli_constraints PROPERTIES LABELS gate_p5
        PASS_REGULAR_EXPRESSION "\"feasible\":true.*\"ok\":true")
    add_test(NAME gate_p5_cli_cost COMMAND morphogen-cli evaluate ${MORPHOGEN_ARCH_DATA}/four_rooms_m.json
        --cost ${MORPHOGEN_ARCH_DATA}/cost_placeholder.json)
    set_tests_properties(gate_p5_cli_cost PROPERTIES LABELS gate_p5
        PASS_REGULAR_EXPRESSION "\"cost.estimate\":{\"unit\":\"usd\",\"value\":184564")
    add_test(NAME gate_p5_cli_invalid COMMAND morphogen-cli evaluate ${MORPHOGEN_ARCH_DATA}/appendix_a.json)
    set_tests_properties(gate_p5_cli_invalid PROPERTIES LABELS gate_p5
        PASS_REGULAR_EXPRESSION "\"reachable_from_entry\":{\"unit\":\"1\",\"value\":0.0}.*\"valid\":false}.*\"UNREACHABLE_ROOM\"")
    add_test(NAME gate_p5_cli_unknown_metric COMMAND morphogen-cli evaluate ${MORPHOGEN_ARCH_DATA}/appendix_a_connected.json
        --constraints ${MORPHOGEN_CONSTRAINT_DATA}/architecture_example.json)
    set_tests_properties(gate_p5_cli_unknown_metric PROPERTIES LABELS gate_p5
        PASS_REGULAR_EXPRESSION "\"feasible\":false.*\"code\":\"UNKNOWN_METRIC\"")
    add_test(NAME gate_p5_cli_render COMMAND morphogen-cli render ${MORPHOGEN_ARCH_DATA}/four_rooms_m.json
        --view plan --out ${PROJECT_BINARY_DIR}/gate_p5_cli_plan.png)
    set_tests_properties(gate_p5_cli_render PROPERTIES LABELS gate_p5
        PASS_REGULAR_EXPRESSION "\"height\":720,.*\"width\":560},\"errors\":\\[\\],\"ok\":true")
    add_test(NAME gate_p5_cli_render_bad_view COMMAND morphogen-cli render ${MORPHOGEN_ARCH_DATA}/four_rooms_m.json
        --view section --out ${PROJECT_BINARY_DIR}/gate_p5_cli_section.png)
    set_tests_properties(gate_p5_cli_render_bad_view PROPERTIES LABELS gate_p5
        PASS_REGULAR_EXPRESSION "\"code\":\"INVALID_ARGUMENT\"")
endif()
