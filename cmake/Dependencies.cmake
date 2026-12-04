# Third-party dependencies, fetched at configure time and pinned by SHA256.
# To bump one: change URL and URL_HASH together, and record it in third_party/README.md.
# SYSTEM marks their headers as system headers, so our /W4 and -Wall flags do not report warnings inside them.

include(FetchContent)

# Extracted files get the extraction time as their timestamp, so a changed URL always triggers a rebuild.
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

# GLFW 3.4 (release asset), fetched only when MORPHOGEN_BUILD_VIEWER is ON. Only the library: no docs, tests, examples or install rules.
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw
    URL https://github.com/glfw/glfw/releases/download/3.4/glfw-3.4.zip
    URL_HASH SHA256=b5ec004b2712fd08e8861dc271428f048775200a2df719ccf575143ba749a3e9
    SYSTEM
)

# doctest 2.4.12 (tag archive), fetched only when MORPHOGEN_BUILD_TESTS is ON. Header-only, provides doctest::doctest.
# 2.4.12, not 2.4.11: 2.4.11's CMakeLists declares cmake_minimum_required(VERSION 3.0), which CMake 4 rejects.
set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(doctest
    URL https://github.com/doctest/doctest/archive/refs/tags/v2.4.12.tar.gz
    URL_HASH SHA256=73381c7aa4dee704bd935609668cf41880ea7f19fa0504a200e13b74999c2d70
    SYSTEM
)

# nlohmann_json 3.11.3 (release asset json.tar.xz). Header-only, provides nlohmann_json::nlohmann_json.
set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
    SYSTEM
)

set(MORPHOGEN_FETCH nlohmann_json)
if(MORPHOGEN_BUILD_VIEWER)
    list(APPEND MORPHOGEN_FETCH glfw)
endif()
if(MORPHOGEN_BUILD_TESTS)
    list(APPEND MORPHOGEN_FETCH doctest)
endif()
FetchContent_MakeAvailable(${MORPHOGEN_FETCH})

# stb_image_write, vendored in third_party/stb (see third_party/README.md).
add_library(morphogen_stb INTERFACE)
target_include_directories(morphogen_stb SYSTEM INTERFACE ${PROJECT_SOURCE_DIR}/third_party/stb)
add_library(morphogen::stb ALIAS morphogen_stb)
