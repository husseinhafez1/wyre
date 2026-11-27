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
    volkLoadInstance(instance.instance);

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
    volkLoadDevice(device.device);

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

    // CREATE RENDER PASS
    VkAttachmentDescription color_attachment = {};
    color_attachment.format = swapchain.image_format;
    color_attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    color_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color_attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color_attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color_attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color_attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference color_attachment_ref = {};
    color_attachment_ref.attachment = 0;
    color_attachment_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass = {};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color_attachment_ref;

    VkSubpassDependency dependency = {};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.srcAccessMask = 0;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo render_pass_info = {};
    render_pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    render_pass_info.attachmentCount = 1;
    render_pass_info.pAttachments = &color_attachment;
    render_pass_info.subpassCount = 1;
    render_pass_info.pSubpasses = &subpass;
    render_pass_info.dependencyCount = 1;
    render_pass_info.pDependencies = &dependency;

    VkRenderPass render_pass;
    if (disp.createRenderPass(&render_pass_info, nullptr, &render_pass) != VK_SUCCESS) {
        std::cerr << "failed to create render pass\n";
        destroy_window_glfw(window);
        return -1;
    }


    while (!glfwWindowShouldClose(window)) {

        glfwPollEvents();

        
    }

    destroy_window_glfw(window);
    return 0;
}
