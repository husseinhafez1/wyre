#include "vkutils.h"

constexpr const char* MODEL_PATH = "res/models/viking_room.obj";
constexpr const char* TEXTURE_PATH = "res/textures/viking_room.png";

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

    // FIND DEPTH FORMAT
    VkFormat depth_format = find_depth_format(physical_device.physical_device);

    // CREATE DESCRIPTOR SET LAYOUT
    VkDescriptorSetLayout descriptor_set_layout = create_descriptor_set_layout(disp);

    // CREATE GRAPHICS PIPELINE
    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    VkPipeline graphics_pipeline = create_graphics_pipeline(swapchain, disp, msaa, depth_format, descriptor_set_layout, pipeline_layout);

    // CREATE COMMAND POOL
    VkCommandPool command_pool = create_command_pool(device, disp);

    // CREATE DEPTH RESOURCES
    VkImage depth_image = VK_NULL_HANDLE;
    VmaAllocation depth_allocation = nullptr;
    VkImageView depth_view = VK_NULL_HANDLE;
    if (!create_depth_resources(allocator, swapchain, msaa, disp, depth_format, depth_image, depth_allocation, depth_view)) {
        assert(false);
    }

    // CREATE TEXTURE IMAGE (staging buffer -> device-local image)
    VkImage texture_image = VK_NULL_HANDLE;
    VmaAllocation texture_image_allocation = nullptr;
    if (!create_texture_image(allocator, disp, command_pool, gq, TEXTURE_PATH, texture_image, texture_image_allocation)) {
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

    // LOAD MODEL
    const Model model = load_obj(MODEL_PATH);

    // CREATE VERTEX BUFFER (staging buffer -> device-local buffer)
    VkBuffer vertex_buffer = VK_NULL_HANDLE;
    VmaAllocation vertex_buffer_allocation = nullptr;
    if (!create_vertex_buffer(allocator, disp, command_pool, gq, model.vertices, vertex_buffer, vertex_buffer_allocation)) {
        assert(false);
    }

    // CREATE INDEX BUFFER (staging buffer -> device-local buffer)
    VkBuffer index_buffer = VK_NULL_HANDLE;
    VmaAllocation index_buffer_allocation = nullptr;
    if (!create_index_buffer(allocator, disp, command_pool, gq, model.indices, index_buffer, index_buffer_allocation)) {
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

        int frame_result = draw_frame(disp, swapchain, frames, sc_images, current_frame, gq, pq, graphics_pipeline, pipeline_layout, descriptor_sets, vertex_buffer, index_buffer, static_cast<uint32_t>(model.indices.size()), allocator, uniform_buffer_allocations, uniform_buffers_mapped, msaa_image, msaa_view, depth_image, depth_view);
        if (frame_result < 0) {
            break;
        }
        if (frame_result > 0) {
            if (recreate_swapchain(allocator, device, swapchain, window, msaa, depth_format, disp, sc_images, msaa_image, msaa_allocation, msaa_view, depth_image, depth_allocation, depth_view) != 0) {
                break;
            }
        }
    }

    // Wait for the device to finish all operations before cleanup
    disp.deviceWaitIdle();

    // CLEANUP
    cleanup(allocator, device, swapchain, instance, surface, window, disp, frames, command_pool, graphics_pipeline, descriptor_set_layout, pipeline_layout, descriptor_pool, vertex_buffer, vertex_buffer_allocation, index_buffer, index_buffer_allocation, texture_image, texture_image_allocation, texture_image_view, texture_sampler, uniform_buffers, uniform_buffer_allocations, sc_images, msaa_image, msaa_allocation, msaa_view, depth_image, depth_allocation, depth_view);

    return 0;
}