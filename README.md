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

GLFW, volk and vk-bootstrap are vendored in `deps/`.