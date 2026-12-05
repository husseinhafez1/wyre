# wyre

wyre is a learning renderer, built to learn Vulkan.

![wyre](images/res.png)

## Requirements

- CMake 3.22+
- A C++20 compiler (Clang)
- Vulkan SDK
- Python 3
- [Slang](https://shader-slang.com/) (`slangc`)

Other dependencies (GLFW, volk, vk-bootstrap, VMA, GLM, stb, tinyobjloader) are vendored in `deps/`.

## Build and run

```sh
cmake -S . -B build
cmake --build build
./build/wyre
```

If `slangc` is not on `PATH`, add `-DWYRE_SLANGC=/path/to/slangc` to the first command.

Validation layers are on by default and off in Release builds. Override with `-DWYRE_ENABLE_VALIDATION=ON|OFF`.

## Tested on

NVIDIA GeForce RTX 2070 Max-Q, Fedora Linux, Clang.