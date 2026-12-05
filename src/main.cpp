#include <cstddef>
#include <volk.h>
#include <vulkan/vulkan_core.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnullability-extension"
#endif
#include <vk_mem_alloc.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include <VkBootstrap.h>
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <iostream>
#include <cassert>
#include <fstream>
#include <vector>
#include <string>
#include <stdexcept>
#include <cstdint>
#include <algorithm>
#include <array>
#include <cstring>
#include <chrono>

#include <stb_image.h>

#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_FORCE_DEFAULT_ALIGNED_GENTYPES
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#define VK_CHECK(x) \
    do { \
        VkResult err = x; \
        assert(err == VK_SUCCESS); \
    } while (0)

constexpr int MAX_FRAMES_IN_FLIGHT = 2;

static bool g_framebuffer_resized = false;

static void framebuffer_resize_callback(GLFWwindow*, int, int) {
    g_framebuffer_resized = true;
}

struct FrameData {
    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    VkSemaphore image_available    = VK_NULL_HANDLE;
    VkFence in_flight              = VK_NULL_HANDLE;
};

struct SwapchainImageData {
    VkImage image               = VK_NULL_HANDLE;
    VkImageView view            = VK_NULL_HANDLE;
    VkSemaphore render_finished = VK_NULL_HANDLE;
};

struct Vertex {
    glm::vec2 pos;
    glm::vec3 color;
    glm::vec2 texCoord;

    static VkVertexInputBindingDescription get_binding_description() {
        VkVertexInputBindingDescription description = {};
        description.binding = 0;
        description.stride = sizeof(Vertex);
        description.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
        return description;
    }

    static std::array<VkVertexInputAttributeDescription, 3> get_attribute_descriptions() {
        std::array<VkVertexInputAttributeDescription, 3> descriptions = {};
        descriptions[0].location = 0;
        descriptions[0].binding = 0;
        descriptions[0].format = VK_FORMAT_R32G32_SFLOAT;
        descriptions[0].offset = offsetof(Vertex, pos);
        descriptions[1].location = 1;
        descriptions[1].binding = 0;
        descriptions[1].format = VK_FORMAT_R32G32B32_SFLOAT;
        descriptions[1].offset = offsetof(Vertex, color);
        descriptions[2].location = 2;
        descriptions[2].binding = 0;
        descriptions[2].format = VK_FORMAT_R32G32_SFLOAT;
        descriptions[2].offset = offsetof(Vertex, texCoord);
        return descriptions;
    }
};

static_assert(sizeof(Vertex) == 28);
static_assert(offsetof(Vertex, pos) == 0);
static_assert(offsetof(Vertex, color) == 8);
static_assert(offsetof(Vertex, texCoord) == 20);

const std::vector<Vertex> vertices = {
    {{-0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f}},
    {{0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}},
    {{0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}},
    {{-0.5f, 0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}}
};

const std::vector<uint16_t> indices = {
    0, 1, 2, 2, 3, 0
};

constexpr VkFormat TEXTURE_FORMAT = VK_FORMAT_R8G8B8A8_SRGB;

struct UniformBufferObject {
    glm::mat4 model;
    glm::mat4 view;
    glm::mat4 proj;
};

static_assert(sizeof(UniformBufferObject) == 192);
static_assert(offsetof(UniformBufferObject, model) == 0);
static_assert(offsetof(UniformBufferObject, view) == 64);
static_assert(offsetof(UniformBufferObject, proj) == 128);

vkb::Instance create_instance() {
    vkb::InstanceBuilder ib;
    // TODO: right now validation layers are enabled always need to have it enabled only in debug mode
    auto inst_ret = ib.set_app_name("wyre").request_validation_layers(true).use_default_debug_messenger().set_minimum_instance_version(VK_API_VERSION_1_4).build();
    assert(inst_ret);
    vkb::Instance instance = inst_ret.value();
    return instance;
}

vkb::PhysicalDevice create_physical_device(vkb::Instance instance, VkSurfaceKHR surface) {
    VkPhysicalDeviceFeatures features = {};
    features.samplerAnisotropy = VK_TRUE;

    VkPhysicalDeviceVulkan11Features features_11 = {};
    features_11.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
    features_11.shaderDrawParameters = VK_TRUE;

    VkPhysicalDeviceVulkan13Features features_13 = {};
    features_13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    features_13.dynamicRendering = VK_TRUE;
    features_13.synchronization2 = VK_TRUE;

    vkb::PhysicalDeviceSelector selector {instance};
    auto phys_ret = selector.set_surface(surface).set_minimum_version(1, 4).prefer_gpu_device_type(vkb::PreferredDeviceType::discrete).allow_any_gpu_device_type(true).set_required_features(features).set_required_features_11(features_11).set_required_features_13(features_13).select();
    assert(phys_ret);

    vkb::PhysicalDevice physical_device = phys_ret.value();
    std::cout << "Picked device name: " << physical_device.properties.deviceName << std::endl;

    return physical_device;
}

vkb::Device create_device(vkb::PhysicalDevice physical_device) {
    vkb::DeviceBuilder device_builder {physical_device};
    auto dev_ret = device_builder.build();
    assert(dev_ret);
    vkb::Device device = dev_ret.value();
    return device;
}

VkExtent2D choose_swap_extent(const VkSurfaceCapabilitiesKHR& capabilities, GLFWwindow* window) {
    if (capabilities.currentExtent.width != UINT32_MAX) {
        return capabilities.currentExtent;
    } else {
        int width = 0, height = 0;
        glfwGetFramebufferSize(window, &width, &height);

        VkExtent2D actual_extent = { static_cast<uint32_t>(width), static_cast<uint32_t>(height) };
        actual_extent.width = std::clamp(actual_extent.width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
        actual_extent.height = std::clamp(actual_extent.height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);

        return actual_extent;
    }
}

uint32_t choose_swap_image_count(const VkSurfaceCapabilitiesKHR& capabilities) {
    auto min_image_count = std::max(3u, capabilities.minImageCount);
    if (capabilities.maxImageCount > 0 && min_image_count > capabilities.maxImageCount) {
        min_image_count = capabilities.maxImageCount;
    }
    return min_image_count;
}

int create_swapchain(vkb::Device device, vkb::Swapchain& swapchain, GLFWwindow* window) {
    int fb_w = 0, fb_h = 0;
    glfwGetFramebufferSize(window, &fb_w, &fb_h);

    vkb::SwapchainBuilder swapchain_builder{device};
    uint32_t  format_count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(device.physical_device, device.surface, &format_count, nullptr);
    std::vector<VkSurfaceFormatKHR> surface_formats(format_count);
    if (format_count > 0) {
        vkGetPhysicalDeviceSurfaceFormatsKHR(device.physical_device, device.surface, &format_count, surface_formats.data());
    }
    const auto formatIt = std::ranges::find_if(
        surface_formats,
        [](const auto &format) { return format.format == VK_FORMAT_B8G8R8A8_SRGB && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR; });

    if (formatIt == surface_formats.end()) {
        std::cerr << "VK_FORMAT_B8G8R8A8_SRGB with VK_COLOR_SPACE_SRGB_NONLINEAR_KHR not supported by the surface\n";
        return -1;
    }

    uint32_t present_mode_count = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(device.physical_device, device.surface, &present_mode_count, nullptr);
    std::vector<VkPresentModeKHR> present_modes(present_mode_count);
    if (present_mode_count > 0) {
        vkGetPhysicalDeviceSurfacePresentModesKHR(device.physical_device, device.surface, &present_mode_count, present_modes.data());
    }
    VkPresentModeKHR present_mode;
    assert(std::ranges::find(present_modes, VK_PRESENT_MODE_FIFO_KHR) != present_modes.end()); // FIFO is guaranteed to be supported
    if (std::ranges::find(present_modes, VK_PRESENT_MODE_MAILBOX_KHR) != present_modes.end()) {
        present_mode = VK_PRESENT_MODE_MAILBOX_KHR;
    } else {
        present_mode = VK_PRESENT_MODE_FIFO_KHR;
    }
    VkSurfaceCapabilitiesKHR surface_capabilities;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device.physical_device, device.surface, &surface_capabilities);
    VkExtent2D swap_extent = choose_swap_extent(surface_capabilities, window);
    uint32_t swap_image_count = choose_swap_image_count(surface_capabilities);
    swapchain_builder.set_desired_extent(swap_extent.width, swap_extent.height).set_desired_present_mode(present_mode).set_desired_format({VK_FORMAT_B8G8R8A8_SRGB, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}).set_desired_min_image_count(swap_image_count);
    auto swap_ret = swapchain_builder.set_old_swapchain(swapchain).build();
    assert(swap_ret); // should probably return here and handle it in main to free up the resources
    vkb::destroy_swapchain(swapchain);
    swapchain = swap_ret.value();
    return 0;
}

int get_queues(vkb::Device device, VkQueue &gq, VkQueue &pq) {
    auto gq_ret = device.get_queue(vkb::QueueType::graphics);
    assert(gq_ret); // should probably return here and handle it in main to free up the resources
    gq = gq_ret.value();

    auto pq_ret = device.get_queue(vkb::QueueType::present);
    assert(pq_ret); // should probably return here and handle it in main to free up the resources
    pq = pq_ret.value();

    return 0;
}

std::vector<char> readFile(const std::string& filename) {
    std::ifstream file(filename, std::ios::ate | std::ios::binary);

    if (!file.is_open()) {
        throw std::runtime_error("failed to open file: " + filename);
    }

    size_t file_size = (size_t)file.tellg();
    std::vector<char> buffer(file_size);

    file.seekg(0);
    file.read(buffer.data(), static_cast<std::streamsize>(file_size));

    file.close();

    return buffer;
}

GLFWwindow* create_window_glfw(const char* name = "", bool resize = true) {
    auto ret = glfwInit();
    if (ret == GLFW_FALSE) {
        std::cerr << "failed to initialize glfw";
        return nullptr;
    }
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    if (!resize) glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);

    return glfwCreateWindow(1024, 768, name, NULL, NULL);
}

void destroy_window_glfw(GLFWwindow* window) {
    glfwDestroyWindow(window);
    glfwTerminate();
}

VkSurfaceKHR create_surface_glfw(VkInstance instance, GLFWwindow* window, VkAllocationCallbacks* allocator = nullptr) {
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkResult err = glfwCreateWindowSurface(instance, window, allocator, &surface);
    if (err) {
        const char* err_msg;
        int ret = glfwGetError(&err_msg);
        if (ret != 0) {
            std::cout << ret << " ";
            if (err_msg != nullptr) std::cout << err_msg;
            std::cout << "\n";
        }
        surface = VK_NULL_HANDLE;
    }
    return surface;
}

[[nodiscard]] VkShaderModule createShaderModule(const vkb::DispatchTable& disp, const std::vector<char>& code) {
    VkShaderModuleCreateInfo create_info = {};
    create_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    create_info.codeSize = code.size() * sizeof(char);
    create_info.pCode = reinterpret_cast<const uint32_t*>(code.data());

    VkShaderModule shaderModule;
    if (disp.createShaderModule(&create_info, nullptr, &shaderModule) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }

    return shaderModule;
}

VkDescriptorSetLayout create_descriptor_set_layout(const vkb::DispatchTable& disp) {
    std::array<VkDescriptorSetLayoutBinding, 2> bindings = {};

    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    bindings[0].pImmutableSamplers = nullptr;

    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].pImmutableSamplers = nullptr;

    VkDescriptorSetLayoutCreateInfo layout_info = {};
    layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout_info.bindingCount = static_cast<uint32_t>(bindings.size());
    layout_info.pBindings = bindings.data();

    VkDescriptorSetLayout descriptor_set_layout = VK_NULL_HANDLE;
    if (disp.createDescriptorSetLayout(&layout_info, nullptr, &descriptor_set_layout) != VK_SUCCESS) {
        std::cerr << "failed to create descriptor set layout\n";
        assert(false);
    }

    return descriptor_set_layout;
}

VkPipeline create_graphics_pipeline(vkb::Swapchain swapchain, vkb::DispatchTable disp, VkSampleCountFlagBits msaa, VkDescriptorSetLayout descriptor_set_layout, VkPipelineLayout& pipeline_layout) {
    auto shader_code = readFile("res/shaders/triangle.spv");

    VkShaderModule shader_module = createShaderModule(disp, shader_code);
    if (shader_module == VK_NULL_HANDLE) {
        std::cerr << "failed to create shader module\n";
        assert(false);
    }

    VkPipelineShaderStageCreateInfo vert_stage_info = {};
    vert_stage_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    vert_stage_info.stage = VK_SHADER_STAGE_VERTEX_BIT;
    vert_stage_info.module = shader_module;
    vert_stage_info.pName = "vertMain";

    VkPipelineShaderStageCreateInfo frag_stage_info = {};
    frag_stage_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    frag_stage_info.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    frag_stage_info.module = shader_module;
    frag_stage_info.pName = "fragMain";

    VkPipelineShaderStageCreateInfo shader_stages[] = { vert_stage_info, frag_stage_info };

    auto binding_description = Vertex::get_binding_description();
    auto attribute_descriptions = Vertex::get_attribute_descriptions();

    VkPipelineVertexInputStateCreateInfo vertex_input_info = {};
    vertex_input_info.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertex_input_info.vertexBindingDescriptionCount = 1;
    vertex_input_info.pVertexBindingDescriptions = &binding_description;
    vertex_input_info.vertexAttributeDescriptionCount = static_cast<uint32_t>(attribute_descriptions.size());
    vertex_input_info.pVertexAttributeDescriptions = attribute_descriptions.data();

    VkPipelineInputAssemblyStateCreateInfo input_assembly = {};
    input_assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    input_assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    input_assembly.primitiveRestartEnable = VK_FALSE;

    VkViewport viewport = {};
    viewport.x = 0.0f;
    viewport.y = static_cast<float>(swapchain.extent.height);
    viewport.width = static_cast<float>(swapchain.extent.width);
    viewport.height = -static_cast<float>(swapchain.extent.height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;

    VkRect2D scissor = {};
    scissor.offset = { 0, 0 };
    scissor.extent = swapchain.extent;

    VkPipelineViewportStateCreateInfo viewport_state = {};
    viewport_state.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport_state.viewportCount = 1;
    viewport_state.pViewports = &viewport;
    viewport_state.scissorCount = 1;
    viewport_state.pScissors = &scissor;

    VkPipelineRasterizationStateCreateInfo rasterizer = {};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.depthClampEnable = VK_FALSE;
    rasterizer.rasterizerDiscardEnable = VK_FALSE;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.lineWidth = 1.0f;
    rasterizer.cullMode = VK_CULL_MODE_BACK_BIT;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.depthBiasEnable = VK_FALSE;

    VkPipelineMultisampleStateCreateInfo multisampling = {};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.sampleShadingEnable = VK_FALSE;
    multisampling.rasterizationSamples = msaa;

    VkPipelineColorBlendAttachmentState colorBlendAttachment = {};
    colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    colorBlendAttachment.blendEnable = VK_FALSE;
    colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;

    VkPipelineColorBlendStateCreateInfo color_blending = {};
    color_blending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    color_blending.logicOpEnable = VK_FALSE;
    color_blending.logicOp = VK_LOGIC_OP_COPY;
    color_blending.attachmentCount = 1;
    color_blending.pAttachments = &colorBlendAttachment;

    VkPipelineLayoutCreateInfo pipeline_layout_info = {};
    pipeline_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipeline_layout_info.setLayoutCount = 1;
    pipeline_layout_info.pSetLayouts = &descriptor_set_layout;
    pipeline_layout_info.pushConstantRangeCount = 0;

    if (disp.createPipelineLayout(&pipeline_layout_info, nullptr, &pipeline_layout) != VK_SUCCESS) {
        std::cout << "failed to create pipeline layout\n";
        assert(false);
    }

    std::vector<VkDynamicState> dynamic_states = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };

    VkPipelineDynamicStateCreateInfo dynamic_info = {};
    dynamic_info.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic_info.dynamicStateCount = static_cast<uint32_t>(dynamic_states.size());
    dynamic_info.pDynamicStates = dynamic_states.data();

    VkPipelineRenderingCreateInfo rendering_info = {};
    rendering_info.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    rendering_info.colorAttachmentCount = 1;
    rendering_info.pColorAttachmentFormats = &swapchain.image_format;

    VkGraphicsPipelineCreateInfo pipeline_info = {};
    pipeline_info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipeline_info.pNext = &rendering_info;
    pipeline_info.stageCount = 2;
    pipeline_info.pStages = shader_stages;
    pipeline_info.pVertexInputState = &vertex_input_info;
    pipeline_info.pInputAssemblyState = &input_assembly;
    pipeline_info.pViewportState = &viewport_state;
    pipeline_info.pRasterizationState = &rasterizer;
    pipeline_info.pMultisampleState = &multisampling;
    pipeline_info.pColorBlendState = &color_blending;
    pipeline_info.pDynamicState = &dynamic_info;
    pipeline_info.layout = pipeline_layout;
    pipeline_info.renderPass = VK_NULL_HANDLE;
    pipeline_info.subpass = 0;
    pipeline_info.basePipelineHandle = VK_NULL_HANDLE;

    VkPipeline graphics_pipeline;
    if (disp.createGraphicsPipelines(VK_NULL_HANDLE, 1, &pipeline_info, nullptr, &graphics_pipeline) != VK_SUCCESS) {
        std::cout << "failed to create pipline\n";
        assert(false);
    }

    disp.destroyShaderModule(shader_module, nullptr);

    return graphics_pipeline;
}

VkCommandPool create_command_pool(vkb::Device device, vkb::DispatchTable disp) {
    VkCommandPoolCreateInfo pool_info = {};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = device.get_queue_index(vkb::QueueType::graphics).value();
    VkCommandPool command_pool;
    if (disp.createCommandPool(&pool_info, nullptr, &command_pool) != VK_SUCCESS) {
        std::cerr << "failed to create command pool";
        assert(false);
    }
    return command_pool;
}

std::vector<FrameData> create_frame_data(VkCommandPool command_pool, vkb::DispatchTable disp) {
    std::vector<FrameData> frames(MAX_FRAMES_IN_FLIGHT);
    for (auto& frame : frames) {
        VkCommandBufferAllocateInfo alloc_info = {};
        alloc_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        alloc_info.commandPool = command_pool;
        alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc_info.commandBufferCount = 1;

        if (disp.allocateCommandBuffers(&alloc_info, &frame.command_buffer) != VK_SUCCESS) {
            std::cerr << "failed to allocate command buffer\n";
            assert(false);
        }

        VkSemaphoreCreateInfo semaphore_info = {};
        semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        VkFenceCreateInfo fence_info = {};
        fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;

        if (disp.createSemaphore(&semaphore_info, nullptr, &frame.image_available) != VK_SUCCESS ||
            disp.createFence(&fence_info, nullptr, &frame.in_flight) != VK_SUCCESS) {
            std::cerr << "failed to create frame sync objects\n";
            assert(false);
        }
    }

    return frames;
}

VmaAllocator create_allocator(vkb::Instance instance, vkb::PhysicalDevice physical_device, vkb::Device device) {
    VmaAllocatorCreateInfo allocator_ci = {};
    allocator_ci.instance = instance.instance;
    allocator_ci.physicalDevice = physical_device.physical_device;
    allocator_ci.device = device.device;
    allocator_ci.vulkanApiVersion = device.instance_version;

    VmaVulkanFunctions vulkan_functions = {};
    VkResult result = vmaImportVulkanFunctionsFromVolk(&allocator_ci, &vulkan_functions);
    assert(result == VK_SUCCESS);
    allocator_ci.pVulkanFunctions = &vulkan_functions;

    VmaAllocator allocator = nullptr;
    result = vmaCreateAllocator(&allocator_ci, &allocator);
    assert(result == VK_SUCCESS);
    return allocator;
}

bool create_buffer(VmaAllocator allocator, VkDeviceSize size, VkBufferUsageFlags usage, const VmaAllocationCreateInfo& alloc_info, VkBuffer& buffer, VmaAllocation& allocation, VmaAllocationInfo* allocation_info = nullptr) {
    VkBufferCreateInfo buffer_info = {};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = size;
    buffer_info.usage = usage;
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vmaCreateBuffer(allocator, &buffer_info, &alloc_info, &buffer, &allocation, allocation_info) != VK_SUCCESS) {
        std::cerr << "failed to create buffer\n";
        return false;
    }

    return true;
}

bool create_image(VmaAllocator allocator, uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling, VkImageUsageFlags usage, VkImage& image, VmaAllocation& allocation) {
    VkImageCreateInfo image_info = {};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.format = format;
    image_info.extent = { width, height, 1 };
    image_info.mipLevels = 1;
    image_info.arrayLayers = 1;
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.tiling = tiling;
    image_info.usage = usage;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VmaAllocationCreateInfo alloc_info = {};
    alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

    if (vmaCreateImage(allocator, &image_info, &alloc_info, &image, &allocation, nullptr) != VK_SUCCESS) {
        std::cerr << "failed to create image\n";
        return false;
    }

    return true;
}

bool create_image_view(const vkb::DispatchTable& disp, VkImage image, VkFormat format, VkImageView& image_view) {
    VkImageViewCreateInfo view_info = {};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = image;
    view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = format;
    view_info.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

    if (disp.createImageView(&view_info, nullptr, &image_view) != VK_SUCCESS) {
        std::cerr << "failed to create image view\n";
        return false;
    }

    return true;
}

bool create_texture_image_view(const vkb::DispatchTable& disp, VkImage texture_image, VkImageView& texture_image_view) {
    return create_image_view(disp, texture_image, TEXTURE_FORMAT, texture_image_view);
}

void destroy_texture_image(VmaAllocator allocator, VkImage& texture_image, VmaAllocation& texture_image_allocation) {
    if (texture_image) vmaDestroyImage(allocator, texture_image, texture_image_allocation);
    texture_image = VK_NULL_HANDLE;
    texture_image_allocation = nullptr;
}

void destroy_vertex_buffer(VmaAllocator allocator, VkBuffer& vertex_buffer, VmaAllocation& vertex_buffer_allocation) {
    if (vertex_buffer) vmaDestroyBuffer(allocator, vertex_buffer, vertex_buffer_allocation);
    vertex_buffer = VK_NULL_HANDLE;
    vertex_buffer_allocation = nullptr;
}

void destroy_index_buffer(VmaAllocator allocator, VkBuffer& index_buffer, VmaAllocation& index_buffer_allocation) {
    if (index_buffer) vmaDestroyBuffer(allocator, index_buffer, index_buffer_allocation);
    index_buffer = VK_NULL_HANDLE;
    index_buffer_allocation = nullptr;
}

bool begin_single_time_commands(const vkb::DispatchTable& disp, VkCommandPool command_pool, VkCommandBuffer& command_buffer) {
    VkCommandBufferAllocateInfo alloc_info = {};
    alloc_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    alloc_info.commandPool = command_pool;
    alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc_info.commandBufferCount = 1;

    if (disp.allocateCommandBuffers(&alloc_info, &command_buffer) != VK_SUCCESS) {
        std::cerr << "failed to allocate single-time command buffer\n";
        command_buffer = VK_NULL_HANDLE;
        return false;
    }

    VkCommandBufferBeginInfo begin_info = {};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (disp.beginCommandBuffer(command_buffer, &begin_info) != VK_SUCCESS) {
        std::cerr << "failed to begin single-time command buffer\n";
        disp.freeCommandBuffers(command_pool, 1, &command_buffer);
        command_buffer = VK_NULL_HANDLE;
        return false;
    }

    return true;
}

bool end_single_time_commands(const vkb::DispatchTable& disp, VkCommandPool command_pool, VkQueue graphics_queue, VkCommandBuffer command_buffer) {
    if (disp.endCommandBuffer(command_buffer) != VK_SUCCESS) {
        std::cerr << "failed to record single-time command buffer\n";
        disp.freeCommandBuffers(command_pool, 1, &command_buffer);
        return false;
    }

    VkSubmitInfo submit_info = {};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &command_buffer;
    if (disp.queueSubmit(graphics_queue, 1, &submit_info, VK_NULL_HANDLE) != VK_SUCCESS) {
        std::cerr << "failed to submit single-time command buffer\n";
        disp.freeCommandBuffers(command_pool, 1, &command_buffer);
        return false;
    }

    if (disp.queueWaitIdle(graphics_queue) != VK_SUCCESS) {
        std::cerr << "failed to wait for single-time command buffer\n";
        disp.freeCommandBuffers(command_pool, 1, &command_buffer);
        return false;
    }

    disp.freeCommandBuffers(command_pool, 1, &command_buffer);
    return true;
}

void abort_single_time_commands(const vkb::DispatchTable& disp, VkCommandPool command_pool, VkCommandBuffer& command_buffer) {
    if (command_buffer == VK_NULL_HANDLE) return;
    disp.endCommandBuffer(command_buffer);
    disp.freeCommandBuffers(command_pool, 1, &command_buffer);
    command_buffer = VK_NULL_HANDLE;
}

bool transition_image_layout(const vkb::DispatchTable& disp, VkCommandBuffer command_buffer, VkImage image, VkImageLayout old_layout, VkImageLayout new_layout) {
    VkImageMemoryBarrier2 barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.oldLayout = old_layout;
    barrier.newLayout = new_layout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

    if (old_layout == VK_IMAGE_LAYOUT_UNDEFINED && new_layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_NONE;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    } else if (old_layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && new_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
    } else {
        std::cerr << "unsupported layout transition\n";
        return false;
    }

    VkDependencyInfo dependency_info = {};
    dependency_info.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dependency_info.imageMemoryBarrierCount = 1;
    dependency_info.pImageMemoryBarriers = &barrier;

    disp.cmdPipelineBarrier2(command_buffer, &dependency_info);
    return true;
}

void copy_buffer_to_image(const vkb::DispatchTable& disp, VkCommandBuffer command_buffer, VkBuffer buffer, VkImage image, uint32_t width, uint32_t height) {
    VkBufferImageCopy region = {};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = { 0, 0, 0 };
    region.imageExtent = { width, height, 1 };

    disp.cmdCopyBufferToImage(command_buffer, buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
}

bool copy_buffer(const vkb::DispatchTable& disp, VkCommandPool command_pool, VkQueue graphics_queue, VkBuffer src_buffer, VkBuffer dst_buffer, VkDeviceSize size) {
    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    if (!begin_single_time_commands(disp, command_pool, command_buffer)) {
        return false;
    }

    VkBufferCopy copy_region = {};
    copy_region.srcOffset = 0;
    copy_region.dstOffset = 0;
    copy_region.size = size;
    disp.cmdCopyBuffer(command_buffer, src_buffer, dst_buffer, 1, &copy_region);

    return end_single_time_commands(disp, command_pool, graphics_queue, command_buffer);
}

bool create_texture_image(VmaAllocator allocator, const vkb::DispatchTable& disp, VkCommandPool command_pool, VkQueue graphics_queue, const char* path, VkImage& texture_image, VmaAllocation& texture_image_allocation) {
    int tex_width = 0;
    int tex_height = 0;
    int tex_channels = 0;
    stbi_uc* pixels = stbi_load(path, &tex_width, &tex_height, &tex_channels, STBI_rgb_alpha);
    if (pixels == nullptr) {
        std::cerr << "failed to load texture image: " << path << "\n";
        return false;
    }

    VkDeviceSize image_size = static_cast<VkDeviceSize>(tex_width) * static_cast<VkDeviceSize>(tex_height) * 4;

    VkBuffer staging_buffer = VK_NULL_HANDLE;
    VmaAllocation staging_allocation = nullptr;
    VmaAllocationInfo staging_info = {};
    VmaAllocationCreateInfo staging_alloc_info = {};
    staging_alloc_info.usage = VMA_MEMORY_USAGE_AUTO;
    staging_alloc_info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

    if (!create_buffer(allocator, image_size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, staging_alloc_info, staging_buffer, staging_allocation, &staging_info)) {
        stbi_image_free(pixels);
        return false;
    }

    std::memcpy(staging_info.pMappedData, pixels, image_size);
    stbi_image_free(pixels);

    if (vmaFlushAllocation(allocator, staging_allocation, 0, image_size) != VK_SUCCESS) {
        std::cerr << "failed to flush texture staging buffer\n";
        vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
        return false;
    }

    if (!create_image(allocator, static_cast<uint32_t>(tex_width), static_cast<uint32_t>(tex_height), TEXTURE_FORMAT, VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, texture_image, texture_image_allocation)) {
        vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
        return false;
    }

    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    if (!begin_single_time_commands(disp, command_pool, command_buffer)) {
        vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
        destroy_texture_image(allocator, texture_image, texture_image_allocation);
        return false;
    }

    if (!transition_image_layout(disp, command_buffer, texture_image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)) {
        abort_single_time_commands(disp, command_pool, command_buffer);
        vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
        destroy_texture_image(allocator, texture_image, texture_image_allocation);
        return false;
    }

    copy_buffer_to_image(disp, command_buffer, staging_buffer, texture_image, static_cast<uint32_t>(tex_width), static_cast<uint32_t>(tex_height));

    if (!transition_image_layout(disp, command_buffer, texture_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)) {
        abort_single_time_commands(disp, command_pool, command_buffer);
        vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
        destroy_texture_image(allocator, texture_image, texture_image_allocation);
        return false;
    }

    if (!end_single_time_commands(disp, command_pool, graphics_queue, command_buffer)) {
        vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
        destroy_texture_image(allocator, texture_image, texture_image_allocation);
        return false;
    }

    vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
    return true;
}

VkSampler create_texture_sampler(const vkb::PhysicalDevice& physical_device, const vkb::DispatchTable& disp) {
    VkSamplerCreateInfo sampler_info = {};
    sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler_info.magFilter = VK_FILTER_LINEAR;
    sampler_info.minFilter = VK_FILTER_LINEAR;
    sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler_info.anisotropyEnable = VK_TRUE;
    sampler_info.maxAnisotropy = physical_device.properties.limits.maxSamplerAnisotropy;
    sampler_info.compareEnable = VK_FALSE;
    sampler_info.compareOp = VK_COMPARE_OP_ALWAYS;
    sampler_info.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    sampler_info.unnormalizedCoordinates = VK_FALSE;
    sampler_info.mipLodBias = 0.0f;
    sampler_info.minLod = 0.0f;
    sampler_info.maxLod = 0.0f;

    VkSampler sampler = VK_NULL_HANDLE;
    if (disp.createSampler(&sampler_info, nullptr, &sampler) != VK_SUCCESS) {
        std::cerr << "failed to create texture sampler\n";
        return VK_NULL_HANDLE;
    }

    return sampler;
}

bool create_vertex_buffer(VmaAllocator allocator, const vkb::DispatchTable& disp, VkCommandPool command_pool, VkQueue graphics_queue, const std::vector<Vertex>& vertex_data, VkBuffer& vertex_buffer, VmaAllocation& vertex_buffer_allocation) {
    VkDeviceSize buffer_size = sizeof(Vertex) * vertex_data.size();

    VkBuffer staging_buffer = VK_NULL_HANDLE;
    VmaAllocation staging_allocation = nullptr;
    VmaAllocationInfo staging_info = {};
    VmaAllocationCreateInfo staging_alloc_info = {};
    staging_alloc_info.usage = VMA_MEMORY_USAGE_AUTO;
    staging_alloc_info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

    if (!create_buffer(allocator, buffer_size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, staging_alloc_info, staging_buffer, staging_allocation, &staging_info)) {
        return false;
    }

    std::memcpy(staging_info.pMappedData, vertex_data.data(), buffer_size);
    if (vmaFlushAllocation(allocator, staging_allocation, 0, buffer_size) != VK_SUCCESS) {
        std::cerr << "failed to flush staging buffer\n";
        vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
        return false;
    }

    VmaAllocationCreateInfo vertex_alloc_info = {};
    vertex_alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

    if (!create_buffer(allocator, buffer_size, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, vertex_alloc_info, vertex_buffer, vertex_buffer_allocation)) {
        vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
        return false;
    }

    if (!copy_buffer(disp, command_pool, graphics_queue, staging_buffer, vertex_buffer, buffer_size)) {
        vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
        destroy_vertex_buffer(allocator, vertex_buffer, vertex_buffer_allocation);
        return false;
    }

    vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
    return true;
}

bool create_index_buffer(VmaAllocator allocator, const vkb::DispatchTable& disp, VkCommandPool command_pool, VkQueue graphics_queue, const std::vector<uint16_t>& index_data, VkBuffer& index_buffer, VmaAllocation& index_buffer_allocation) {
    VkDeviceSize buffer_size = sizeof(uint16_t) * index_data.size();

    VkBuffer staging_buffer = VK_NULL_HANDLE;
    VmaAllocation staging_allocation = nullptr;
    VmaAllocationInfo staging_info = {};
    VmaAllocationCreateInfo staging_alloc_info = {};
    staging_alloc_info.usage = VMA_MEMORY_USAGE_AUTO;
    staging_alloc_info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

    if (!create_buffer(allocator, buffer_size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, staging_alloc_info, staging_buffer, staging_allocation, &staging_info)) {
        return false;
    }

    std::memcpy(staging_info.pMappedData, index_data.data(), buffer_size);
    if (vmaFlushAllocation(allocator, staging_allocation, 0, buffer_size) != VK_SUCCESS) {
        std::cerr << "failed to flush staging buffer\n";
        vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
        return false;
    }

    VmaAllocationCreateInfo index_alloc_info = {};
    index_alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

    if (!create_buffer(allocator, buffer_size, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, index_alloc_info, index_buffer, index_buffer_allocation)) {
        vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
        return false;
    }

    if (!copy_buffer(disp, command_pool, graphics_queue, staging_buffer, index_buffer, buffer_size)) {
        vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
        destroy_index_buffer(allocator, index_buffer, index_buffer_allocation);
        return false;
    }

    vmaDestroyBuffer(allocator, staging_buffer, staging_allocation);
    return true;
}

bool create_uniform_buffers(VmaAllocator allocator, std::vector<VkBuffer>& uniform_buffers, std::vector<VmaAllocation>& uniform_buffer_allocations, std::vector<void*>& uniform_buffers_mapped) {
    VkDeviceSize buffer_size = sizeof(UniformBufferObject);

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        VkBuffer buffer = VK_NULL_HANDLE;
        VmaAllocation allocation = nullptr;
        VmaAllocationInfo allocation_info = {};
        VmaAllocationCreateInfo alloc_info = {};
        alloc_info.usage = VMA_MEMORY_USAGE_AUTO;
        alloc_info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

        if (!create_buffer(allocator, buffer_size, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, alloc_info, buffer, allocation, &allocation_info)) {
            return false;
        }

        uniform_buffers.push_back(buffer);
        uniform_buffer_allocations.push_back(allocation);
        uniform_buffers_mapped.push_back(allocation_info.pMappedData);
    }

    return true;
}

void destroy_uniform_buffers(VmaAllocator allocator, std::vector<VkBuffer>& uniform_buffers, std::vector<VmaAllocation>& uniform_buffer_allocations) {
    for (size_t i = 0; i < uniform_buffers.size(); ++i) {
        vmaDestroyBuffer(allocator, uniform_buffers[i], uniform_buffer_allocations[i]);
    }
    uniform_buffers.clear();
    uniform_buffer_allocations.clear();
}

void update_uniform_buffer(uint32_t current_frame, VmaAllocator allocator, const std::vector<VmaAllocation>& uniform_buffer_allocations, const std::vector<void*>& uniform_buffers_mapped, VkExtent2D extent) {
    if (extent.width == 0 || extent.height == 0) return;

    static auto start_time = std::chrono::high_resolution_clock::now();
    auto current_time = std::chrono::high_resolution_clock::now();
    float time = std::chrono::duration<float, std::chrono::seconds::period>(current_time - start_time).count();

    UniformBufferObject ubo{};
    ubo.model = glm::rotate(glm::mat4(1.0f), time * glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    ubo.view = glm::lookAt(glm::vec3(2.0f, 2.0f, 2.0f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    ubo.proj = glm::perspective(glm::radians(45.0f), static_cast<float>(extent.width) / static_cast<float>(extent.height), 0.1f, 10.0f);

    std::memcpy(uniform_buffers_mapped[current_frame], &ubo, sizeof(ubo));
    if (vmaFlushAllocation(allocator, uniform_buffer_allocations[current_frame], 0, sizeof(ubo)) != VK_SUCCESS) {
        std::cerr << "failed to flush uniform buffer\n";
    }
}

VkDescriptorPool create_descriptor_pool(const vkb::DispatchTable& disp) {
    std::array<VkDescriptorPoolSize, 2> pool_sizes = {};

    pool_sizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    pool_sizes[0].descriptorCount = MAX_FRAMES_IN_FLIGHT;

    pool_sizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    pool_sizes[1].descriptorCount = MAX_FRAMES_IN_FLIGHT;

    VkDescriptorPoolCreateInfo pool_info = {};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    pool_info.maxSets = MAX_FRAMES_IN_FLIGHT;
    pool_info.poolSizeCount = static_cast<uint32_t>(pool_sizes.size());
    pool_info.pPoolSizes = pool_sizes.data();

    VkDescriptorPool descriptor_pool = VK_NULL_HANDLE;
    if (disp.createDescriptorPool(&pool_info, nullptr, &descriptor_pool) != VK_SUCCESS) {
        std::cerr << "failed to create descriptor pool\n";
        assert(false);
    }

    return descriptor_pool;
}

bool create_descriptor_sets(const vkb::DispatchTable& disp, VkDescriptorPool descriptor_pool, VkDescriptorSetLayout descriptor_set_layout, const std::vector<VkBuffer>& uniform_buffers, VkImageView texture_image_view, VkSampler texture_sampler, std::vector<VkDescriptorSet>& descriptor_sets) {
    std::vector<VkDescriptorSetLayout> layouts(MAX_FRAMES_IN_FLIGHT, descriptor_set_layout);

    VkDescriptorSetAllocateInfo alloc_info = {};
    alloc_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    alloc_info.descriptorPool = descriptor_pool;
    alloc_info.descriptorSetCount = static_cast<uint32_t>(layouts.size());
    alloc_info.pSetLayouts = layouts.data();

    descriptor_sets.resize(MAX_FRAMES_IN_FLIGHT);
    if (disp.allocateDescriptorSets(&alloc_info, descriptor_sets.data()) != VK_SUCCESS) {
        std::cerr << "failed to allocate descriptor sets\n";
        return false;
    }

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        VkDescriptorBufferInfo buffer_info = {};
        buffer_info.buffer = uniform_buffers[i];
        buffer_info.offset = 0;
        buffer_info.range = sizeof(UniformBufferObject);

        VkDescriptorImageInfo image_info = {};
        image_info.sampler = texture_sampler;
        image_info.imageView = texture_image_view;
        image_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        std::array<VkWriteDescriptorSet, 2> descriptor_writes = {};

        descriptor_writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptor_writes[0].dstSet = descriptor_sets[i];
        descriptor_writes[0].dstBinding = 0;
        descriptor_writes[0].dstArrayElement = 0;
        descriptor_writes[0].descriptorCount = 1;
        descriptor_writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        descriptor_writes[0].pBufferInfo = &buffer_info;

        descriptor_writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptor_writes[1].dstSet = descriptor_sets[i];
        descriptor_writes[1].dstBinding = 1;
        descriptor_writes[1].dstArrayElement = 0;
        descriptor_writes[1].descriptorCount = 1;
        descriptor_writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptor_writes[1].pImageInfo = &image_info;

        disp.updateDescriptorSets(static_cast<uint32_t>(descriptor_writes.size()), descriptor_writes.data(), 0, nullptr);
    }

    return true;
}

VkSampleCountFlagBits pick_msaa_sample_count(vkb::PhysicalDevice physical_device) {
    VkPhysicalDeviceProperties phys_props;
    vkGetPhysicalDeviceProperties(physical_device.physical_device, &phys_props);

    VkSampleCountFlags sample_counts = phys_props.limits.framebufferColorSampleCounts;
    if      (sample_counts & VK_SAMPLE_COUNT_8_BIT) return VK_SAMPLE_COUNT_8_BIT;
    else if (sample_counts & VK_SAMPLE_COUNT_4_BIT) return VK_SAMPLE_COUNT_4_BIT;
    else if (sample_counts & VK_SAMPLE_COUNT_2_BIT) return VK_SAMPLE_COUNT_2_BIT;
    return VK_SAMPLE_COUNT_1_BIT;
}

bool create_msaa_resources(VmaAllocator allocator, const vkb::Swapchain& swapchain, VkSampleCountFlagBits msaa, const vkb::DispatchTable& disp, VkImage& msaa_image, VmaAllocation& msaa_allocation, VkImageView& msaa_view) {
    VkImageCreateInfo img = {};
    img.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    img.imageType = VK_IMAGE_TYPE_2D;
    img.format = swapchain.image_format;
    img.extent = { swapchain.extent.width, swapchain.extent.height, 1 };
    img.mipLevels = 1;
    img.arrayLayers = 1;
    img.samples = msaa;
    img.tiling = VK_IMAGE_TILING_OPTIMAL;
    img.usage = VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    img.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    img.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VmaAllocationCreateInfo alloc_info = {};
    alloc_info.usage = VMA_MEMORY_USAGE_AUTO;

    if (vmaCreateImage(allocator, &img, &alloc_info, &msaa_image, &msaa_allocation, nullptr) != VK_SUCCESS) {
        std::cerr << "failed to create msaa image\n";
        return false;
    }

    if (!create_image_view(disp, msaa_image, swapchain.image_format, msaa_view)) {
        std::cerr << "failed to create msaa image view\n";
        return false;
    }
    return true;
}

void destroy_msaa_resources(VmaAllocator allocator, const vkb::DispatchTable& disp, VkImage& msaa_image, VmaAllocation& msaa_allocation, VkImageView& msaa_view) {
    if (msaa_view)  disp.destroyImageView(msaa_view, nullptr);
    if (msaa_image) vmaDestroyImage(allocator, msaa_image, msaa_allocation);
    msaa_view = VK_NULL_HANDLE;
    msaa_image = VK_NULL_HANDLE;
    msaa_allocation = nullptr;
}

bool create_swapchain_image_data(VmaAllocator allocator, vkb::Swapchain& swapchain, VkSampleCountFlagBits msaa, const vkb::DispatchTable& disp, VkImage& msaa_image, VmaAllocation& msaa_allocation, VkImageView& msaa_view, std::vector<SwapchainImageData>& sc_images) {
    if (!create_msaa_resources(allocator, swapchain, msaa, disp, msaa_image, msaa_allocation, msaa_view)) return false;

    auto images_ret = swapchain.get_images();
    if (!images_ret) return false;

    auto& images = images_ret.value();

    sc_images.resize(images.size());
    for (size_t i = 0; i < images.size(); i++) {
        sc_images[i].image = images[i];
        if (!create_image_view(disp, images[i], swapchain.image_format, sc_images[i].view)) {
            return false;
        }

        VkSemaphoreCreateInfo semaphore_info = {};
        semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        if (disp.createSemaphore(&semaphore_info, nullptr, &sc_images[i].render_finished) != VK_SUCCESS) {
            std::cerr << "failed to create render-finished semaphore\n";
            return false;
        }
    }
    return true;
}

void destroy_swapchain_image_data(VmaAllocator allocator, const vkb::DispatchTable& disp, std::vector<SwapchainImageData>& sc_images, VkImage& msaa_image, VmaAllocation& msaa_allocation, VkImageView& msaa_view) {
    for (auto& s : sc_images) {
        if (s.render_finished) disp.destroySemaphore(s.render_finished, nullptr);
        if (s.view)            disp.destroyImageView(s.view, nullptr);
    }
    sc_images.clear();
    destroy_msaa_resources(allocator, disp, msaa_image, msaa_allocation, msaa_view);
}

int record_command_buffer(const vkb::DispatchTable& disp, VkCommandBuffer command_buffer, VkPipeline graphics_pipeline, VkPipelineLayout pipeline_layout, VkDescriptorSet descriptor_set, VkBuffer vertex_buffer, VkBuffer index_buffer, VkExtent2D extent, std::vector<SwapchainImageData> swapchain_images, VkImage msaa_image, VkImageView msaa_view, uint32_t image_index) {
    VkCommandBufferBeginInfo begin_info = {};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    if (disp.beginCommandBuffer(command_buffer, &begin_info) != VK_SUCCESS) {
        std::cerr << "failed to begin command buffer\n";
        return -1;
    }

    VkImageMemoryBarrier2 barriers[2] = {};
    for (auto& barrier : barriers) {
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_NONE;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    }
    barriers[0].image = msaa_image;
    barriers[1].image = swapchain_images[image_index].image;

    VkDependencyInfo dependency_info = {};
    dependency_info.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dependency_info.imageMemoryBarrierCount = 2;
    dependency_info.pImageMemoryBarriers = barriers;

    disp.cmdPipelineBarrier2(command_buffer, &dependency_info);

    VkClearValue clear_color = VkClearValue{ .color = { { 0.0f, 0.0f, 0.0f, 1.0f } } };

    VkRenderingAttachmentInfo attachment_info = {};
    attachment_info.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    attachment_info.imageView = msaa_view;
    attachment_info.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachment_info.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
    attachment_info.resolveImageView = swapchain_images[image_index].view;
    attachment_info.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachment_info.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment_info.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment_info.clearValue = clear_color;

    VkRenderingInfo rendering_info = {};
    rendering_info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering_info.renderArea.offset = { 0, 0 };
    rendering_info.renderArea.extent = extent;
    rendering_info.layerCount = 1;
    rendering_info.colorAttachmentCount = 1;
    rendering_info.pColorAttachments = &attachment_info;

    disp.cmdBeginRendering(command_buffer, &rendering_info);
    disp.cmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, graphics_pipeline);

    VkBuffer vertex_buffers[] = { vertex_buffer };
    VkDeviceSize vertex_offsets[] = { 0 };
    disp.cmdBindVertexBuffers(command_buffer, 0, 1, vertex_buffers, vertex_offsets);
    disp.cmdBindIndexBuffer(command_buffer, index_buffer, 0, VK_INDEX_TYPE_UINT16);
    disp.cmdBindDescriptorSets(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout, 0, 1, &descriptor_set, 0, nullptr);

    VkViewport viewport = {};
    viewport.x = 0.0f;
    viewport.y = static_cast<float>(extent.height);
    viewport.width = static_cast<float>(extent.width);
    viewport.height = -static_cast<float>(extent.height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    disp.cmdSetViewport(command_buffer, 0, 1, &viewport);
    VkRect2D scissor = {};
    scissor.offset = { 0, 0 };
    scissor.extent = extent;
    disp.cmdSetScissor(command_buffer, 0, 1, &scissor);
    disp.cmdDrawIndexed(command_buffer, static_cast<uint32_t>(indices.size()), 1, 0, 0, 0);
    disp.cmdEndRendering(command_buffer);

    VkImageMemoryBarrier2 barrier_end = {};
    barrier_end.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier_end.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrier_end.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    barrier_end.dstStageMask = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;
    barrier_end.dstAccessMask = VK_ACCESS_2_NONE;
    barrier_end.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrier_end.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    barrier_end.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier_end.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier_end.image = swapchain_images[image_index].image;
    barrier_end.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

    VkDependencyInfo end_dependency_info = {};
    end_dependency_info.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    end_dependency_info.imageMemoryBarrierCount = 1;
    end_dependency_info.pImageMemoryBarriers = &barrier_end;

    disp.cmdPipelineBarrier2(command_buffer, &end_dependency_info);

    if (disp.endCommandBuffer(command_buffer) != VK_SUCCESS) {
        std::cerr << "failed to record command buffer\n";
        return -1;
    }

    return 0;
}

int draw_frame(const vkb::DispatchTable& disp, vkb::Swapchain& swapchain, std::vector<FrameData>& frames, std::vector<SwapchainImageData>& sc_images, uint32_t& current_frame, VkQueue gq, VkQueue pq, VkPipeline graphics_pipeline, VkPipelineLayout pipeline_layout, const std::vector<VkDescriptorSet>& descriptor_sets, VkBuffer vertex_buffer, VkBuffer index_buffer, VmaAllocator allocator, const std::vector<VmaAllocation>& uniform_buffer_allocations, const std::vector<void*>& uniform_buffers_mapped, VkImage msaa_image, VkImageView msaa_view) {
    FrameData& frame = frames[current_frame];

    auto fence_result = disp.waitForFences(1, &frame.in_flight, VK_TRUE, UINT64_MAX);
    if (fence_result != VK_SUCCESS) {
        std::cerr << "failed to wait for fence\n";
        return -1;
    }
    disp.resetFences(1, &frame.in_flight);

    uint32_t image_index = 0;
    VkResult result = disp.acquireNextImageKHR(
        swapchain.swapchain, UINT64_MAX, frame.image_available, VK_NULL_HANDLE, &image_index);

    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        return 1; // caller recreates the swapchain; fence was not reset yet
    } else if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        std::cerr << "failed to acquire swapchain image\n";
        return -1;
    }

    // only reset the fence once we know we'll submit work
    auto reset_result = disp.resetFences(1, &frame.in_flight);
    if (reset_result != VK_SUCCESS) {
        std::cerr << "failed to reset fence\n";
        return -1;
    }

    SwapchainImageData& sc_image = sc_images[image_index];

    update_uniform_buffer(current_frame, allocator, uniform_buffer_allocations, uniform_buffers_mapped, swapchain.extent);

    disp.resetCommandBuffer(frame.command_buffer, 0);
    if (record_command_buffer(disp, frame.command_buffer, graphics_pipeline, pipeline_layout, descriptor_sets[current_frame], vertex_buffer, index_buffer, swapchain.extent, sc_images, msaa_image, msaa_view, image_index) != 0) {
        return -1;
    }

    // SUBMIT
    VkSemaphore wait_semaphores[]      = { frame.image_available };
    VkPipelineStageFlags wait_stages[] = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };
    VkSemaphore signal_semaphores[]    = { sc_image.render_finished };

    VkSubmitInfo submit_info = {};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.waitSemaphoreCount = 1;
    submit_info.pWaitSemaphores = wait_semaphores;
    submit_info.pWaitDstStageMask = wait_stages;
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &frame.command_buffer;
    submit_info.signalSemaphoreCount = 1;
    submit_info.pSignalSemaphores = signal_semaphores;

    if (disp.queueSubmit(gq, 1, &submit_info, frame.in_flight) != VK_SUCCESS) {
        std::cerr << "failed to submit draw command buffer\n";
        return -1;
    }

    // PRESENT
    VkSwapchainKHR swapchains[] = { swapchain.swapchain };

    VkPresentInfoKHR present_info = {};
    present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present_info.waitSemaphoreCount = 1;
    present_info.pWaitSemaphores = signal_semaphores;
    present_info.swapchainCount = 1;
    present_info.pSwapchains = swapchains;
    present_info.pImageIndices = &image_index;

    result = disp.queuePresentKHR(pq, &present_info);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR || g_framebuffer_resized) {
        g_framebuffer_resized = false;
        return 1; // caller recreates the swapchain
    } else if (result != VK_SUCCESS) {
        std::cerr << "failed to present swapchain image\n";
        return -1;
    }

    current_frame = (current_frame + 1) % MAX_FRAMES_IN_FLIGHT;
    return 0;
}

int recreate_swapchain(VmaAllocator allocator, vkb::Device device, vkb::Swapchain& swapchain, GLFWwindow* window, VkSampleCountFlagBits msaa, const vkb::DispatchTable& disp, std::vector<SwapchainImageData>& sc_images, VkImage& msaa_image, VmaAllocation& msaa_allocation, VkImageView& msaa_view) {
    disp.deviceWaitIdle();
    destroy_swapchain_image_data(allocator, disp, sc_images, msaa_image, msaa_allocation, msaa_view);

    if (create_swapchain(device, swapchain, window) != 0) return -1;
    if (!create_swapchain_image_data(allocator, swapchain, msaa, disp, msaa_image, msaa_allocation, msaa_view, sc_images)) return -1;
    return 0;
}

void cleanup(VmaAllocator allocator, vkb::Device device, vkb::Swapchain& swapchain, vkb::Instance instance, VkSurfaceKHR surface, GLFWwindow* window, const vkb::DispatchTable& disp, std::vector<FrameData>& frames, VkCommandPool command_pool, VkPipeline graphics_pipeline, VkDescriptorSetLayout& descriptor_set_layout, VkPipelineLayout& pipeline_layout, VkDescriptorPool& descriptor_pool, VkBuffer& vertex_buffer, VmaAllocation& vertex_buffer_allocation, VkBuffer& index_buffer, VmaAllocation& index_buffer_allocation, VkImage& texture_image, VmaAllocation& texture_image_allocation, VkImageView& texture_image_view, VkSampler& texture_sampler, std::vector<VkBuffer>& uniform_buffers, std::vector<VmaAllocation>& uniform_buffer_allocations, std::vector<SwapchainImageData>& sc_images, VkImage& msaa_image, VmaAllocation& msaa_allocation, VkImageView& msaa_view) {
    disp.deviceWaitIdle();

    destroy_swapchain_image_data(allocator, disp, sc_images, msaa_image, msaa_allocation, msaa_view);

    for (auto& frame : frames) {
        disp.destroySemaphore(frame.image_available, nullptr);
        disp.destroyFence(frame.in_flight, nullptr);
    }

    disp.destroyCommandPool(command_pool, nullptr); // also frees the command buffers

    disp.destroyPipeline(graphics_pipeline, nullptr);
    disp.destroyPipelineLayout(pipeline_layout, nullptr);
    disp.destroyDescriptorPool(descriptor_pool, nullptr);
    disp.destroyDescriptorSetLayout(descriptor_set_layout, nullptr);
    destroy_vertex_buffer(allocator, vertex_buffer, vertex_buffer_allocation);
    destroy_index_buffer(allocator, index_buffer, index_buffer_allocation);
    if (texture_sampler)    disp.destroySampler(texture_sampler, nullptr);
    if (texture_image_view) disp.destroyImageView(texture_image_view, nullptr);
    destroy_texture_image(allocator, texture_image, texture_image_allocation);
    texture_sampler = VK_NULL_HANDLE;
    texture_image_view = VK_NULL_HANDLE;
    destroy_uniform_buffers(allocator, uniform_buffers, uniform_buffer_allocations);

    vkb::destroy_swapchain(swapchain);
    vmaDestroyAllocator(allocator);
    vkb::destroy_device(device);
    vkb::destroy_surface(instance, surface);
    vkb::destroy_instance(instance);
    destroy_window_glfw(window);
}

int main() {

    std::cout << "Hello wyre!" << std::endl;

    // INITIALIZE VOLK
    VkResult volkResult = volkInitialize();
    assert(volkResult == VK_SUCCESS);


    // CREATE DEVICE
    vkb::Instance instance = create_instance();
    volkLoadInstance(instance.instance);

    GLFWwindow* window = create_window_glfw("wyre");

    VkSurfaceKHR surface = create_surface_glfw(instance.instance, window);
    assert(surface);

    vkb::PhysicalDevice physical_device = create_physical_device(instance, surface);

    vkb::Device device = create_device(physical_device);
    volkLoadDevice(device.device);

    vkb::DispatchTable disp = device.make_table();

    // CREATE VMA ALLOCATOR
    VmaAllocator allocator = create_allocator(instance, physical_device, device);

    // PICK MSAA SAMPLE COUNT
    VkSampleCountFlagBits msaa = pick_msaa_sample_count(physical_device);

    // CREATE SWAPCHAIN
    vkb::Swapchain swapchain;
    if (create_swapchain(device, swapchain, window) != 0) {
        destroy_window_glfw(window);
        return 1;
    }

    // GET QUEUES
    VkQueue gq, pq;
    get_queues(device, gq, pq); // check if returns 0

    // CREATE DESCRIPTOR SET LAYOUT
    VkDescriptorSetLayout descriptor_set_layout = create_descriptor_set_layout(disp);

    // CREATE GRAPHICS PIPELINE
    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    VkPipeline graphics_pipeline = create_graphics_pipeline(swapchain, disp, msaa, descriptor_set_layout, pipeline_layout);

    // CREATE COMMAND POOL
    VkCommandPool command_pool = create_command_pool(device, disp);

    // CREATE TEXTURE IMAGE (staging buffer -> device-local image)
    VkImage texture_image = VK_NULL_HANDLE;
    VmaAllocation texture_image_allocation = nullptr;
    if (!create_texture_image(allocator, disp, command_pool, gq, "res/textures/texture.jpg", texture_image, texture_image_allocation)) {
        assert(false);
    }

    // CREATE TEXTURE IMAGE VIEW
    VkImageView texture_image_view = VK_NULL_HANDLE;
    if (!create_texture_image_view(disp, texture_image, texture_image_view)) {
        assert(false);
    }

    // CREATE TEXTURE SAMPLER
    VkSampler texture_sampler = create_texture_sampler(physical_device, disp);
    if (texture_sampler == VK_NULL_HANDLE) {
        assert(false);
    }

    // CREATE VERTEX BUFFER (staging buffer -> device-local buffer)
    VkBuffer vertex_buffer = VK_NULL_HANDLE;
    VmaAllocation vertex_buffer_allocation = nullptr;
    if (!create_vertex_buffer(allocator, disp, command_pool, gq, vertices, vertex_buffer, vertex_buffer_allocation)) {
        assert(false);
    }

    // CREATE INDEX BUFFER (staging buffer -> device-local buffer)
    VkBuffer index_buffer = VK_NULL_HANDLE;
    VmaAllocation index_buffer_allocation = nullptr;
    if (!create_index_buffer(allocator, disp, command_pool, gq, indices, index_buffer, index_buffer_allocation)) {
        assert(false);
    }

    // CREATE UNIFORM BUFFERS (one per frame in flight, persistently mapped)
    std::vector<VkBuffer> uniform_buffers;
    std::vector<VmaAllocation> uniform_buffer_allocations;
    std::vector<void*> uniform_buffers_mapped;
    if (!create_uniform_buffers(allocator, uniform_buffers, uniform_buffer_allocations, uniform_buffers_mapped)) {
        assert(false);
    }

    // CREATE DESCRIPTOR POOL
    VkDescriptorPool descriptor_pool = create_descriptor_pool(disp);

    // ALLOCATE AND UPDATE DESCRIPTOR SETS
    std::vector<VkDescriptorSet> descriptor_sets;
    if (!create_descriptor_sets(disp, descriptor_pool, descriptor_set_layout, uniform_buffers, texture_image_view, texture_sampler, descriptor_sets)) {
        assert(false);
    }

    glfwSetFramebufferSizeCallback(window, framebuffer_resize_callback);

    // CREATE FRAME DATA (one per frame in flight)
    std::vector<FrameData> frames = create_frame_data(command_pool, disp);

    // MSAA RESOURCES (depend on swapchain extent, so recreated with the swapchain)
    VkImage       msaa_image      = VK_NULL_HANDLE;
    VmaAllocation msaa_allocation = nullptr;
    VkImageView   msaa_view       = VK_NULL_HANDLE;

    // SWAPCHAIN IMAGE DATA (msaa image, image views, render-finished semaphores)
    std::vector<SwapchainImageData> sc_images;

    if (!create_swapchain_image_data(allocator, swapchain, msaa, disp, msaa_image, msaa_allocation, msaa_view, sc_images)) {
        destroy_window_glfw(window);
        return 1;
    }

    // MAIN LOOP
    uint32_t current_frame = 0;

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }

        int frame_result = draw_frame(disp, swapchain, frames, sc_images, current_frame, gq, pq, graphics_pipeline, pipeline_layout, descriptor_sets, vertex_buffer, index_buffer, allocator, uniform_buffer_allocations, uniform_buffers_mapped, msaa_image, msaa_view);
        if (frame_result < 0) {
            break;
        }
        if (frame_result > 0) {
            if (recreate_swapchain(allocator, device, swapchain, window, msaa, disp, sc_images, msaa_image, msaa_allocation, msaa_view) != 0) {
                break;
            }
        }
    }

    // Wait for the device to finish all operations before cleanup
    disp.deviceWaitIdle();

    // CLEANUP
    cleanup(allocator, device, swapchain, instance, surface, window, disp, frames, command_pool, graphics_pipeline, descriptor_set_layout, pipeline_layout, descriptor_pool, vertex_buffer, vertex_buffer_allocation, index_buffer, index_buffer_allocation, texture_image, texture_image_allocation, texture_image_view, texture_sampler, uniform_buffers, uniform_buffer_allocations, sc_images, msaa_image, msaa_allocation, msaa_view);

    return 0;
}