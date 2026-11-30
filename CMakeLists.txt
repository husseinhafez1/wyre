cmake_minimum_required(VERSION 3.22)

project(wyre LANGUAGES C CXX)

# Emit compile_commands.json so clangd/IDEs can resolve the include paths
# (src/, deps/glfw, deps/volk, deps/vk-bootstrap) and stop showing false errors.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(WARNING "wyre is built with Clang; detected CXX ${CMAKE_CXX_COMPILER_ID}.")
endif()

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

# All sources and headers live under src/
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
    ${Vulkan_INCLUDE_DIRS}
)
target_link_libraries(wyre PRIVATE
    glfw
    volk::volk
    vk-bootstrap::vk-bootstrap
    Vulkan::Vulkan
    GPUOpen::VulkanMemoryAllocator
)

# VMA is used together with volk: it gets all Vulkan entry points from
# vmaImportVulkanFunctionsFromVolk(), so it must not load/declare its own.
target_compile_definitions(wyre PRIVATE
    VMA_STATIC_VULKAN_FUNCTIONS=0
    VMA_DYNAMIC_VULKAN_FUNCTIONS=0
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(wyre PRIVATE -Wall -Wextra -Wpedantic)

    # VMA's implementation is third-party; don't drown the build in its warnings.
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/vma.cpp"
        PROPERTIES COMPILE_OPTIONS "-w")
endif()

# ---------------------------------------------------------------------------
# Shaders: res/shaders/*.{vert,frag,...} -> res/shaders/*.{vert,frag,...}.spv
# The .spv files are written next to their sources.
# ---------------------------------------------------------------------------
set(WYRE_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/res/shaders")

# glslc ships with the Vulkan SDK (FindVulkan exposes it); glslangValidator is the fallback.
find_program(WYRE_GLSLC NAMES glslc HINTS "${Vulkan_GLSLC_EXECUTABLE}")
if(NOT WYRE_GLSLC AND Vulkan_GLSLC_EXECUTABLE)
    set(WYRE_GLSLC "${Vulkan_GLSLC_EXECUTABLE}")
endif()
find_program(WYRE_GLSLANG NAMES glslangValidator HINTS "${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE}")

file(GLOB WYRE_SHADER_SOURCES CONFIGURE_DEPENDS
    "${WYRE_SHADER_DIR}/*.vert"
    "${WYRE_SHADER_DIR}/*.frag"
    "${WYRE_SHADER_DIR}/*.comp"
    "${WYRE_SHADER_DIR}/*.geom"
    "${WYRE_SHADER_DIR}/*.tesc"
    "${WYRE_SHADER_DIR}/*.tese"
)

if(NOT WYRE_SHADER_SOURCES)
    message(WARNING "No shaders found in ${WYRE_SHADER_DIR}")
elseif(NOT WYRE_GLSLC AND NOT WYRE_GLSLANG)
    message(WARNING "Neither glslc nor glslangValidator found; shaders will not be compiled.")
else()
    set(WYRE_SPV_FILES "")
    foreach(shader IN LISTS WYRE_SHADER_SOURCES)
        set(spv "${shader}.spv")

        if(WYRE_GLSLC)
            set(compile_cmd "${WYRE_GLSLC}" "${shader}" -o "${spv}")
        else()
            set(compile_cmd "${WYRE_GLSLANG}" -V "${shader}" -o "${spv}")
        endif()

        get_filename_component(shader_name "${shader}" NAME)
        add_custom_command(
            OUTPUT "${spv}"
            COMMAND ${compile_cmd}
            DEPENDS "${shader}"
            COMMENT "Compiling shader ${shader_name}"
            VERBATIM
        )
        list(APPEND WYRE_SPV_FILES "${spv}")
    endforeach()

    add_custom_target(shaders ALL DEPENDS ${WYRE_SPV_FILES})
    add_dependencies(wyre shaders)
endif()