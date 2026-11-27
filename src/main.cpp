#include <volk.h>
#include <VkBootstrap.h>
#include <vulkan/vulkan_core.h>
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <iostream>
#include <cassert>

#define VK_CHECK(x) \
    do { \
        vk::Result err = x; \
        assert(err == vk::Result::eSuccess); \
    } while (0)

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

int main() {

    std::cout << "Hello wyre!" << std::endl;

    // INITIALIZE VOLK
    VkResult volkResult = volkInitialize();
    assert(volkResult == VK_SUCCESS);


    // CREATE DEVICE
    vkb::InstanceBuilder ib;
    auto inst_ret = ib.set_app_name("wyre").request_validation_layers().use_default_debug_messenger().build();
    if (!inst_ret) {
        std::cerr << "can't create instance";
        return 1;
    }
    vkb::Instance instance = inst_ret.value();

    vkb::InstanceDispatchTable inst_disp = instance.make_table();

    GLFWwindow* window = create_window_glfw("wyre");

    VkSurfaceKHR surface = create_surface_glfw(instance.instance, window);
    assert(surface);

    vkb::PhysicalDeviceSelector selector {instance};
    auto phys_ret = selector.set_surface(surface).set_minimum_version(1, 3).require_dedicated_transfer_queue().select();
    assert(phys_ret);

    vkb::PhysicalDevice physical_device = phys_ret.value();

    vkb::DeviceBuilder device_builder {physical_device};
    auto dev_ret = device_builder.build();
    assert(dev_ret);
    vkb::Device device = dev_ret.value();

    vkb::DispatchTable disp = device.make_table();

    // CREATE SWAPCHAIN
    vkb::SwapchainBuilder swapchain_builder{device};
    auto swap_ret = swapchain_builder.build();
    assert(swap_ret);
    vkb::Swapchain swapchain = swap_ret.value();


    // GET QUEUES
    auto gq_ret = device.get_queue(vkb::QueueType::graphics);
    assert(gq_ret);
    VkQueue gq = gq_ret.value();

    auto pq_ret = device.get_queue(vkb::QueueType::present);
    assert(pq_ret);
    VkQueue pq = pq_ret.value();


    while (!glfwWindowShouldClose(window)) {

        glfwPollEvents();

        
    }

    destroy_window_glfw(window);
    return 0;
}
