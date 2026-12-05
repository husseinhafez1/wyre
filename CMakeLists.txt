cmake_minimum_required(VERSION 3.22)

project(wyre LANGUAGES C CXX)

# Emit compile_commands.json so clangd/IDEs can resolve the include paths
# (src/, deps/) and stop showing false errors.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(WARNING "wyre is built with Clang; detected CXX ${CMAKE_CXX_COMPILER_ID}.")
endif()

# Vulkan validation layers: on by default, off for Release/MinSizeRel builds.
# Override with -DWYRE_ENABLE_VALIDATION=ON/OFF.
if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
    set(WYRE_VALIDATION_DEFAULT OFF)
else()
    set(WYRE_VALIDATION_DEFAULT ON)
endif()
option(WYRE_ENABLE_VALIDATION "Enable Vulkan validation layers" ${WYRE_VALIDATION_DEFAULT})

# Vendored GLFW (deps/glfw)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(deps/glfw EXCLUDE_FROM_ALL)

find_package(Vulkan REQUIRED)

message(STATUS "Vulkan headers: ${Vulkan_INCLUDE_DIRS}")
message(STATUS "Vulkan library: ${Vulkan_LIBRARIES}")

# Vendored volk (deps/volk)
set(VOLK_INSTALL OFF CACHE BOOL "" FORCE)
set(VOLK_HEADERS_ONLY OFF CACHE BOOL "" FORCE)
add_subdirectory(deps/volk EXCLUDE_FROM_ALL)

# Vendored vk-bootstrap (deps/vk-bootstrap)
set(VK_BOOTSTRAP_TEST OFF CACHE BOOL "" FORCE)
set(VK_BOOTSTRAP_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(deps/vk-bootstrap EXCLUDE_FROM_ALL)

# Vendored Vulkan Memory Allocator (deps/vulkan-memory-allocator)
set(VMA_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(deps/vulkan-memory-allocator EXCLUDE_FROM_ALL)

# Vendored GLM (deps/glm)
set(GLM_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(deps/glm EXCLUDE_FROM_ALL)

# All sources and headers live under src/ (main.cpp, vkutils.cpp/.h, utils.*,
# and the third-party implementation files are all picked up by the globs).
file(GLOB_RECURSE WYRE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cxx"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
)
file(GLOB_RECURSE WYRE_HEADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hh"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hxx"
)

if(NOT WYRE_SOURCES)
    message(FATAL_ERROR "No source files found in ${CMAKE_CURRENT_SOURCE_DIR}/src")
endif()

add_executable(wyre ${WYRE_SOURCES} ${WYRE_HEADERS})

target_include_directories(wyre PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/deps/stb"
    "${CMAKE_CURRENT_SOURCE_DIR}/deps/tinyobjloader"
    ${Vulkan_INCLUDE_DIRS}
)
target_link_libraries(wyre PRIVATE
    glfw
    volk::volk
    vk-bootstrap::vk-bootstrap
    Vulkan::Vulkan
    GPUOpen::VulkanMemoryAllocator
    glm::glm
)

# VMA is used together with volk: it gets all Vulkan entry points from
# vmaImportVulkanFunctionsFromVolk(), so it must not load/declare its own.
target_compile_definitions(wyre PRIVATE
    VMA_STATIC_VULKAN_FUNCTIONS=0
    VMA_DYNAMIC_VULKAN_FUNCTIONS=0
)

if(WYRE_ENABLE_VALIDATION)
    target_compile_definitions(wyre PRIVATE WYRE_ENABLE_VALIDATION=1)
endif()
message(STATUS "Vulkan validation layers: ${WYRE_ENABLE_VALIDATION}")

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(wyre PRIVATE -Wall -Wextra -Wpedantic)

    # Third-party implementations; don't drown the build in their warnings.
    set_source_files_properties(
        "${CMAKE_CURRENT_SOURCE_DIR}/src/vma.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/stb_image.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tiny_obj_loader.cpp"
        PROPERTIES COMPILE_OPTIONS "-w"
    )
endif()

# ---------------------------------------------------------------------------
# Shaders: res/shaders/*.slang -> res/shaders/*.spv (one module per source).
# compile_shaders.py owns the slangc invocation and the incremental checks.
# ---------------------------------------------------------------------------
find_package(Python3 COMPONENTS Interpreter)

# Ignore a stale cached path (for example, one pointing into /tmp).
if(WYRE_SLANGC AND NOT EXISTS "${WYRE_SLANGC}")
    message(WARNING "WYRE_SLANGC='${WYRE_SLANGC}' does not exist; searching for slangc again")
    unset(WYRE_SLANGC CACHE)
endif()

find_program(WYRE_SLANGC NAMES slangc
    HINTS "$ENV{HOME}/.local/bin" "$ENV{HOME}/.local/opt/slang/bin" /opt/slang/bin)

if(Python3_Interpreter_FOUND AND WYRE_SLANGC)
    add_custom_target(shaders ALL
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/compile_shaders.py"
                --slangc "${WYRE_SLANGC}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Compiling Slang shaders"
        VERBATIM
    )
    add_dependencies(wyre shaders)
else()
    message(WARNING
        "Python3 or slangc not found; shaders will not be compiled automatically. "
        "Run compile_shaders.py manually or pass -DWYRE_SLANGC=/path/to/slangc.")
endif()