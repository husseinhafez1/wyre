# wyre
Wadu's Yet-another Rendering Engine

A Vulkan renderer written in C++20.

## Tested on

- **GPU:** NVIDIA GeForce RTX 2070 Max-Q
- **OS:** Fedora Linux
- **Compiler:** Clang

Other platforms and hardware haven't been tested.

## Libraries

| Library | Purpose |
|---|---|
| [Vulkan](https://www.vulkan.org/) | Graphics API |
| [GLFW](https://www.glfw.org/) | Windowing, input and surface creation |
| [volk](https://github.com/zeux/volk) | Vulkan meta-loader |
| [vk-bootstrap](https://github.com/charles-lunarg/vk-bootstrap) | Instance, device and swapchain setup |
| [VMA](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) | Vulkan memory allocation |
| [GLM](https://github.com/g-truc/glm) | Matrix and vector math |
| [stb](https://github.com/nothings/stb) | Image loading |
| [tinyobjloader](https://github.com/tinyobjloader/tinyobjloader) | OBJ model loading |
| [Slang](https://shader-slang.com/) | Shader compilation to SPIR-V |

GLFW, volk, vk-bootstrap, VMA, GLM, stb and tinyobjloader are vendored in
`deps/`. The Slang `slangc` compiler is an external dependency.

## Requirements

- CMake 3.22 or newer
- A C++20 compiler (Clang is expected)
- Vulkan SDK (headers and loader)
- Python 3
- Slang (`slangc`) on `PATH`, or its location passed to CMake

## Building

```sh
cmake -S . -B build
cmake --build build
```

If `slangc` is not on `PATH`, point CMake at it:

```sh
cmake -S . -B build -DWYRE_SLANGC=/path/to/slangc
```

CMake also searches `~/.local/bin`, `~/.local/opt/slang/bin`, and
`/opt/slang/bin`. A cached `WYRE_SLANGC` path that no longer exists is ignored
and searched again, so moving the Slang SDK does not require deleting the build
directory.

If `slangc` is unavailable, the build still succeeds as long as the `.spv`
files are already up to date.

The build emits `compile_commands.json` in the build directory, with a symlink
at the project root for clangd and other tooling.

## Shaders

Shader sources live in `res/shaders/`. Each `.slang` file is compiled into a
single SPIR-V module, `<name>.spv`, containing all of its `[shader("...")]`
entry points. For example, `triangle.slang` produces `triangle.spv` with both
`vertMain` and `fragMain`.

`compile_shaders.py` can also be run directly:

```sh
python3 compile_shaders.py
python3 compile_shaders.py --force
python3 compile_shaders.py --slangc /path/to/slangc
```

The CMake `shaders` target invokes the same script automatically.

## Running

```sh
./build/wyre
```
