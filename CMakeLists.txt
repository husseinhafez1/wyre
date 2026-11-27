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
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(wyre PRIVATE -Wall -Wextra -Wpedantic)
endif()
