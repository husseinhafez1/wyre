#include <volk.h>
#include <VkBootstrap.h>
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_raii.hpp>

// volk.h defines VK_NO_PROTOTYPES, so Vulkan-Hpp uses its dynamic dispatcher.
// Its storage must be defined in exactly one translation unit. This has to be
// *after* vulkan.hpp: in this header version the macro expands to the definition.
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

#include <iostream>
#include <cassert>
#include <vector>

#define VK_CHECK(x) \
    do { \
        vk::Result err = x; \
        assert(err == vk::Result::eSuccess); \
    } while (0)



vk::PhysicalDevice pickPhysicalDevice(const std::vector<vk::PhysicalDevice>& physicalDevices) {
    for (auto& device : physicalDevices) {
        vk::PhysicalDeviceProperties properties = device.getProperties();
        if (properties.deviceType == vk::PhysicalDeviceType::eDiscreteGpu) {
            std::cout << "Picked discrete GPU: " << properties.deviceName << std::endl;
            return device;
        }
    }
    if (physicalDevices.empty()) {
        std::cerr << "No physical devices found!" << std::endl;
        return VK_NULL_HANDLE;
    }
    std::cout << "Picked first physical device: " << physicalDevices[0].getProperties().deviceName << std::endl;
    return physicalDevices[0];
}

vk::Instance createInstance() {
    // Should probably check if 1.4 is available via vkEnumerateInstanceVersion.
    vk::ApplicationInfo appInfo = {};
    appInfo.apiVersion = VK_API_VERSION_1_4;

    // Enable validation layers for debugging.
    // Should enable it in debug builds only but for now it is always enabled.
    const char* debugLayers[] = {
        "VK_LAYER_KHRONOS_validation"
    };

    vk::InstanceCreateInfo createInfo = {};
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledLayerCount = sizeof(debugLayers) / sizeof(debugLayers[0]);
    createInfo.ppEnabledLayerNames = debugLayers;

    uint32_t glfwExtensionCount = 0;
    const char** extensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);

    // convert to std::vector for easier management and to possibly add more extensions later.
    std::vector<const char*> extensionList(extensions, extensions + glfwExtensionCount);

    createInfo.enabledExtensionCount = glfwExtensionCount;
    createInfo.ppEnabledExtensionNames = extensionList.data();

    vk::Instance instance = nullptr;
    // probably shouldn't assert here as this can fail if the user doesn't have a vulkan driver installed.
    VK_CHECK(vk::createInstance(&createInfo, nullptr, &instance));

    return instance;
}

VkSurfaceKHR createSurface(vk::Instance instance, GLFWwindow* window) {
    VkSurfaceKHR surface;
    if (glfwCreateWindowSurface(static_cast<VkInstance>(instance), window, nullptr, &surface) != VK_SUCCESS) {
        std::cerr << "Failed to create window surface!" << std::endl;
        return VK_NULL_HANDLE;
    }
    return surface;
}

vk::Device createDevice(vk::PhysicalDevice physicalDevice, uint32_t &familyIndex) {
    familyIndex = 0; // TODO: compute this from queue properties.

    float queuePriorities[] = { 1.0f };

    // std::vector<vk::QueueFamilyProperties> queueFamilyProperties = physicalDevice.getQueueFamilyProperties();

    vk::DeviceQueueCreateInfo queueCreateInfo = {};
    queueCreateInfo.queueFamilyIndex = familyIndex;
    queueCreateInfo.queueCount = 1;
    queueCreateInfo.pQueuePriorities = queuePriorities;

    const char* deviceExtensions[] = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME
    };

    vk::DeviceCreateInfo createInfo = {};
    createInfo.queueCreateInfoCount = 1;
    createInfo.pQueueCreateInfos = &queueCreateInfo;
    createInfo.enabledExtensionCount = sizeof(deviceExtensions) / sizeof(deviceExtensions[0]);
    createInfo.ppEnabledExtensionNames = deviceExtensions;

    vk::Device device;
    VK_CHECK(physicalDevice.createDevice(&createInfo, nullptr, &device));

    return device;
}

int main() {

    std::cout << "Hello wyre!" << std::endl;

    VkResult volkResult = volkInitialize();
    assert(volkResult == VK_SUCCESS);

    int rc = glfwInit();
    assert(rc == GLFW_TRUE);

    // Load the global Vulkan functions through volk.
    // VULKAN_HPP_DEFAULT_DISPATCHER.init(vkGetInstanceProcAddr);

    vkb::InstanceBuilder ib;
    auto inst_ret = ib.set_app_name("wyre").request_validation_layers().use_default_debug_messenger().build();
    if (!inst_ret) {
        std::cerr << "can't create instance";
        return 1;
    }
    vkb::Instance instance = inst_ret.value();
    // vk::Instance instance = createInstance();
    // VULKAN_HPP_DEFAULT_DISPATCHER.init(instance);

    // std::vector<vk::PhysicalDevice> physicalDevices = instance.enumeratePhysicalDevices();

    // vk::PhysicalDevice physicalDevice = pickPhysicalDevice(physicalDevices);
    // assert(physicalDevice);

    // uint32_t familyIndex = 0;
    // vk::Device device = createDevice(physicalDevice, familyIndex);
    // assert(device);
    // VULKAN_HPP_DEFAULT_DISPATCHER.init(device);

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);

    GLFWwindow* window = glfwCreateWindow(1024, 768, "wyre", NULL, NULL);
    assert(window);

    VkSurfaceKHR surface = createSurface(instance.instance, window);
    assert(surface);

    vkb::PhysicalDeviceSelector selector {instance};
    auto phys_ret = selector.set_surface(surface).set_minimum_version(1, 3).require_dedicated_transfer_queue().select();
    assert(phys_ret);

    vkb::DeviceBuilder device_builder {phys_ret.value()};
    auto dev_ret = device_builder.build();
    assert(dev_ret);
    vkb::Device device = dev_ret.value();

    int windowWidth = 0, windowHeight = 0;
    glfwGetWindowSize(window, &windowWidth, &windowHeight);

    // vk::SwapchainCreateInfoKHR swapchainCreateInfo = {};
    // swapchainCreateInfo.surface = surface;
    // swapchainCreateInfo.minImageCount = 2;
    // swapchainCreateInfo.imageFormat = vk::Format::eR8G8B8A8Unorm; // some devices only support BGRA
    // swapchainCreateInfo.imageColorSpace = vk::ColorSpaceKHR::eSrgbNonlinear;
    // swapchainCreateInfo.imageExtent.width = windowWidth;
    // swapchainCreateInfo.imageExtent.height = windowHeight;
    // swapchainCreateInfo.imageArrayLayers = 1;
    // swapchainCreateInfo.imageUsage = vk::ImageUsageFlagBits::eColorAttachment;
    // swapchainCreateInfo.queueFamilyIndexCount = 1;
    // swapchainCreateInfo.pQueueFamilyIndices = &familyIndex;
    // swapchainCreateInfo.presentMode = vk::PresentModeKHR::eFifo;

    // vk::SwapchainKHR swapchain;
    // VK_CHECK(device.createSwapchainKHR(&swapchainCreateInfo, nullptr, &swapchain));

    while (!glfwWindowShouldClose(window)) {

        glfwPollEvents();

        
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
